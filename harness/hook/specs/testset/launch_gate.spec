# Gate 0x1139300(tm rcx, bool dl) and the calls it makes (return addresses inside 0x1139300-0x113969e).
hook gate 1139300
  pre  regs
  post regs
hook gate_dbg 381260
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_down 1056910
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_bbc bbc910
  callers 1139300-113969e
  post regs
hook gate_value 29de7d0
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_query 29decf0
  callers 1139300-113969e
  pre  regs
  post regs
hook gate_pressed 1056720
  callers 1139300-113969e
  pre  regs
  post regs
