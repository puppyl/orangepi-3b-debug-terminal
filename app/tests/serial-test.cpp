#include "serial.h"
#include <QCoreApplication>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto payload = parseSerialHex("00 A1\nFf");
    if (!payload || *payload != QByteArray::fromHex("00a1ff"))
        return 1;
    for (const auto &invalid : {"123", "0xFF", "FG", ""})
        if (parseSerialHex(invalid))
            return 2;
    QByteArray ring("abc");
    if (appendBounded(ring, "de", 4) != 1 || ring != "bcde")
        return 3;
    if (appendBounded(ring, "0123456", 4) != 7 || ring != "3456")
        return 4;
    return 0;
}
