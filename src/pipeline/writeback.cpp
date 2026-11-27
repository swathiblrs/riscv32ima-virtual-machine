#include "pipeline/writeback.hpp"

namespace isa {

WritebackStage::WritebackStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input)
    : hart_(hart), input_(input) {}

void WritebackStage::rising_edge() { pending_ = input_.current(); }

void WritebackStage::falling_edge() {
    if (pending_.valid && !pending_.illegal && !pending_.fetch_fault)
        hart_.write_register(pending_.rd, pending_.result);
}

void WritebackStage::dispatch_ecall(const WritebackServices& services) {
    if (!pending_.valid || pending_.kind != InstructionKind::ecall) return;
    const auto number = hart_.read_register(17);
    const auto a0 = hart_.read_register(10);
    switch (number) {
    case 0: services.exit(a0); break;
    case 0x10: services.putchar(static_cast<std::uint8_t>(a0 & 0xffU)); break;
    case 0x11: set_return(static_cast<std::uint32_t>(services.getchar())); break;
    case 0x20:
        set_return(services.start(a0, hart_.read_register(11), hart_.read_register(12),
                                  hart_.read_register(13)) ? 1U : 0U);
        break;
    case 0x21: services.stop(); break;
    case 0x22: set_return(services.status(a0)); break;
    default: set_return(0xdeadbeefU); break;
    }
}

void WritebackStage::set_return(std::uint32_t value) {
    pending_.rd = 10;
    pending_.result = value;
}

void WritebackStage::set_csr_result(std::uint32_t value) { pending_.result = value; }

} // namespace isa
