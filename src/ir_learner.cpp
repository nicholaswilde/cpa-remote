#include "ir_learner.h"

#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRutils.h>

namespace {

constexpr uint16_t IR_RECV_BUF_SIZE = 512;
constexpr uint8_t IR_RECV_TIMEOUT_MS = 50;
constexpr uint16_t IR_RECV_MIN_RAW_LEN = 8;

IRrecv* irrecv = nullptr;
decode_results results;

bool mapDecodeType(decode_type_t type, IrProtocol* out) {
  switch (type) {
    case NEC:
    case NEC_LIKE:
      *out = IrProtocol::NEC;
      return true;
    case SAMSUNG:
      *out = IrProtocol::SAMSUNG;
      return true;
    case SONY:
      *out = IrProtocol::SONY;
      return true;
    case LG:
    case LG2:
      *out = IrProtocol::LG;
      return true;
    case RC5:
    case RC5X:
      *out = IrProtocol::RC5;
      return true;
    case RC6:
      *out = IrProtocol::RC6;
      return true;
    case PANASONIC:
      *out = IrProtocol::PANASONIC;
      return true;
    case JVC:
      *out = IrProtocol::JVC;
      return true;
    case DENON:
      *out = IrProtocol::DENON;
      return true;
    case SHARP:
      *out = IrProtocol::SHARP;
      return true;
    default:
      return false;
  }
}

}  // namespace

void irLearnBegin(uint8_t rxPin) {
  irLearnEnd();
  irrecv = new IRrecv(rxPin, IR_RECV_BUF_SIZE, IR_RECV_TIMEOUT_MS, true);
  irrecv->enableIRIn(true);
}

void irLearnEnd() {
  if (irrecv != nullptr) {
    irrecv->disableIRIn();
    delete irrecv;
    irrecv = nullptr;
  }
}

bool irLearnIsActive() {
  return irrecv != nullptr;
}

bool irLearnPoll(CapturedIrSignal* out) {
  if (irrecv == nullptr || out == nullptr) {
    return false;
  }
  if (!irrecv->decode(&results)) {
    return false;
  }

  bool captured = false;
  if (!results.repeat && results.rawlen >= IR_RECV_MIN_RAW_LEN) {
    IrProtocol proto = IrProtocol::RAW;
    if (mapDecodeType(results.decode_type, &proto) &&
        encodeDecodedToFlipper(proto, results.value, results.bits, out)) {
      captured = true;
    } else {
      uint16_t* raw = resultToRawArray(&results);
      const uint16_t len = getCorrectedRawLength(&results);
      if (raw != nullptr && len > 0) {
        captured = buildRawCapturedSignal(raw, len, 38000, out);
      }
      delete[] raw;
    }
  }

  irrecv->resume();
  return captured;
}
