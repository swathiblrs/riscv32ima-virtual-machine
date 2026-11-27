#include "runtime/runtime.hpp"
#include "pipeline/decode.hpp"
#include "pipeline/execute.hpp"
#include "pipeline/fetch.hpp"
#include "pipeline/memory.hpp"
#include "pipeline/writeback.hpp"

#include <algorithm>
#include <bit>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace isa {
namespace {
using Latch = PipelineRegister<PipelineInstruction>;

void clear(Latch& latch) {
    latch.write_next({});
    latch.latch();
}

std::uint32_t status_value(HartStatus status) {
    switch (status) {
    case HartStatus::running: return 0;
    case HartStatus::stopped: return 1;
    case HartStatus::store_page_fault: return 2;
    case HartStatus::load_page_fault: return 3;
    case HartStatus::instruction_page_fault: return 4;
    case HartStatus::illegal_instruction: return 5;
    case HartStatus::access_fault: return 6;
    }
    throw std::invalid_argument("unknown hart status");
}

struct HartPipeline {
    PipelineControl control;
    Latch fd, de, em, mw;
    FetchStage fetch;
    DecodeStage decode;
    ExecuteStage execute;
    MemoryStage memory;
    WritebackStage writeback;

    HartPipeline(Machine& machine, MemorySystem& seam, const Config& config, std::size_t id)
        : fetch(seam, id, fd, &control),
          decode(machine.hart(id), fd, de, config.rv32m == Toggle::on,
                 config.rv32a == Toggle::on, &control, &de, &mw),
          execute(machine.hart(id), de, em, mw, control),
          memory(seam, id, em, mw, control), writeback(machine.hart(id), mw) {
        control.precise_faults = true;
    }

    void flush() {
        clear(fd);
        clear(de);
        clear(em);
        clear(mw);
        control = {};
        control.precise_faults = true;
    }
};
} // namespace

struct Runtime::Impl {
    struct Start {
        std::size_t id;
        std::uint32_t satp, pc, opaque;
    };
    struct CsrWrite { std::size_t id; std::uint32_t value; };
    Machine& machine;
    Config config;
    HostIo io;
    MemorySystem seam;
    std::vector<std::unique_ptr<HartPipeline>> harts;
    std::mutex io_mutex;
    std::vector<Start> starts;
    std::vector<CsrWrite> csr_writes;
    std::vector<bool> stop, resume, dormant_clean;
    std::vector<std::uint32_t> resume_pc;
    std::vector<std::optional<HartStatus>> faults;
    std::exception_ptr failure;
    bool exited{};
    int exit_code{};

    Impl(Machine& m, const Config& c, HostIo host)
        : machine(m), config(c), io(std::move(host)), seam(m, c),
          stop(m.hart_count()), resume(m.hart_count()), dormant_clean(m.hart_count()), resume_pc(m.hart_count()), faults(m.hart_count()) {
        if (!io.read_character || !io.write_character)
            throw std::invalid_argument("missing host I/O callback");
        for (std::size_t id = 0; id < machine.hart_count(); ++id)
            harts.push_back(std::make_unique<HartPipeline>(machine, seam, config, id));
    }

    void service_ecall(std::size_t id) {
        WritebackServices services;
        services.exit = [this](std::uint32_t code) {
            exited = true;
            exit_code = std::bit_cast<std::int32_t>(code);
        };
        services.putchar = [this](std::uint8_t character) {
            std::lock_guard lock(io_mutex);
            io.write_character(character);
        };
        services.getchar = [this] {
            std::lock_guard lock(io_mutex);
            return io.read_character();
        };
        services.start = [this](std::uint32_t target, std::uint32_t satp,
                               std::uint32_t pc, std::uint32_t opaque) {
            bool valid = target < machine.hart_count() &&
                         (stop[target] || machine.hart(target).status() != HartStatus::running);
            for (const auto& request : starts)
                if (request.id == target) valid = false;
            if (valid) starts.push_back({target, satp, pc, opaque});
            return valid;
        };
        services.stop = [this, id] { stop[id] = true; };
        services.status = [this](std::uint32_t target) {
            if (target >= machine.hart_count()) return 0xffffffffU;
            for (const auto& start : starts)
                if (start.id == target) return 0U;
            return stop[target] ? 1U : status_value(machine.hart(target).status());
        };
        harts[id]->writeback.dispatch_ecall(services);
    }

    void after_rising() {
        starts.clear();
        csr_writes.clear();
        std::fill(stop.begin(), stop.end(), false);
        std::fill(resume.begin(), resume.end(), false);
        // Every rising-edge reader has finished. Serialize architectural side
        // effects in ascending hart order before the falling phase begins.
        for (std::size_t id = 0; id < harts.size(); ++id) {
            auto& pipe = *harts[id];
            const auto p = pipe.writeback.pending();
            if (!p.valid) continue;
            if (p.illegal || p.fetch_fault) {
                faults[id] = p.illegal ? HartStatus::illegal_instruction : p.fault_status;
                pipe.writeback.discard();
                continue;
            }
            if (exited) { pipe.writeback.discard(); continue; }
            if (p.kind == InstructionKind::ecall || p.kind == InstructionKind::csr ||
                p.kind == InstructionKind::sfence || p.kind == InstructionKind::fence) {
                resume[id] = true;
                resume_pc[id] = p.pc + 4U;
            }
            if (p.kind == InstructionKind::ecall) service_ecall(id);
            if (p.kind == InstructionKind::csr) {
                const auto old = machine.hart(id).read_csr(static_cast<Csr>(p.csr));
                pipe.writeback.set_csr_result(old);
                const auto operation = p.funct3 & 3U;
                const bool write = operation == 1 || p.rs1 != 0;
                if (write) {
                    const auto next = operation == 1 ? p.left :
                                      operation == 2 ? old | p.left : old & ~p.left;
                    csr_writes.push_back({id, next});
                }
            }
            if (p.kind == InstructionKind::sfence)
                seam.sfence_vma(id, p.rs1 == 0 ? std::nullopt : std::optional{p.left},
                    p.rs2 == 0 ? std::nullopt :
                    std::optional{static_cast<std::uint16_t>(p.right & 0x1ffU)});
        }
    }

    void after_falling() {
        // Register/latch publication has finished on every hart. Cross-hart
        // starts and SATP changes are applied here before any next rising read.
        for (const auto& write : csr_writes)
            machine.hart(write.id).write_csr(Csr::satp, write.value);
        for (std::size_t id = 0; id < harts.size(); ++id) {
            if (resume[id]) {
                harts[id]->flush();
                machine.hart(id).set_program_counter(resume_pc[id]);
            }
            if (stop[id]) machine.hart(id).park(HartStatus::stopped);
            if (faults[id]) {
                machine.hart(id).park(*faults[id]);
                faults[id].reset();
            }
            if (machine.hart(id).status() != HartStatus::running) {
                harts[id]->flush();
                if (!dormant_clean[id]) seam.park_hart(id);
                dormant_clean[id] = true;
            } else dormant_clean[id] = false;
        }
        for (const auto& start : starts) {
            auto& hart = machine.hart(start.id);
            harts[start.id]->flush();
            hart.write_csr(Csr::satp, start.satp);
            hart.write_register(13, start.opaque);
            hart.restart(start.pc);
            dormant_clean[start.id] = false;
        }
    }

    bool finished() const {
        if (exited) return true;
        for (std::size_t id = 0; id < machine.hart_count(); ++id)
            if (machine.hart(id).status() == HartStatus::running) return false;
        return true;
    }
};

Runtime::Runtime(Machine& machine, const Config& config, HostIo io)
    : impl_(std::make_unique<Impl>(machine, config, std::move(io))) {}
Runtime::~Runtime() = default;

int Runtime::run(std::size_t maximum_cycles) {
    std::vector<PipelineStage*> stages;
    for (auto& pipe : impl_->harts) {
        stages.insert(stages.end(), {&pipe->fetch, &pipe->decode, &pipe->execute,
                                    &pipe->memory, &pipe->writeback});
    }
    std::size_t ticks = 0;
    PipelineClock clock(std::move(stages), impl_->config.frequency_hz,
        [this] {
            try { impl_->after_rising(); }
            catch (...) { impl_->failure = std::current_exception(); impl_->exited = true; }
        }, [this, &ticks] {
            ++ticks;
            try { impl_->after_falling(); }
            catch (...) { impl_->failure = std::current_exception(); impl_->exited = true; }
        });
    clock.run_until([&] {
        return impl_->finished() || (maximum_cycles != 0 && ticks >= maximum_cycles);
    });
    if (impl_->failure) std::rethrow_exception(impl_->failure);
    if (!impl_->exited && impl_->finished()) {
        for (std::size_t id = 0; id < impl_->machine.hart_count(); ++id)
            if (impl_->machine.hart(id).status() != HartStatus::stopped) return 1;
    }
    return impl_->exit_code;
}

} // namespace isa
