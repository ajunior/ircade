// libFuzzer harness for the protocol parser: any byte sequence must parse
// without crashing, and re-serializing the result must also be safe.
//
//   cmake --preset fuzz && cmake --build build-fuzz
//   ./build-fuzz/fuzz/fuzz_message -max_len=9000 corpus/

#include "ircmessage.h"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const QByteArrayView view(reinterpret_cast<const char *>(data), qsizetype(size));
    const ircade::IrcMessage msg = ircade::IrcMessage::parse(view);
    if (msg.isValid()) {
        const QByteArray wire = msg.serialized();
        // Serialized output must always be a single, bounded line.
        if (wire.size() > ircade::IrcMessage::MaxTagBytes + ircade::IrcMessage::MaxBodyBytes)
            __builtin_trap();
        const qsizetype firstNewline = wire.indexOf('\n');
        if (firstNewline != wire.size() - 1)
            __builtin_trap();
    }
    return 0;
}
