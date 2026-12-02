#include "stdafx.h"
#include "File.h"
#include "NbtIo.h"
#include "Villager114/TradeProgress.h"

#include <cstring>

namespace {
// Raw, big-endian TU18 NBT for an entity with the Version 1 villager compound.
byte villagerRecord[] = {
    10, 0, 0,
    10, 0, 14, 'L', 'c', 'e', 'V', 'i', 'l', 'l', 'a', 'g', 'e', 'r', '1', '1', '4',
    3, 0, 7, 'V', 'e', 'r', 's', 'i', 'o', 'n', 0, 0, 0, 1,
    3, 0, 15, 'T', 'r', 'a', 'd', 'e', 'E', 'x', 'p', 'e', 'r', 'i', 'e', 'n', 'c', 'e', 0, 0, 0, 20,
    3, 0, 15, 'T', 'r', 'a', 'd', 'e', 'R', 'a', 'n', 'k', 'O', 'f', 'f', 'e', 'r', 's', 0, 0, 0, 3,
    1, 0, 16, 'P', 'r', 'o', 'f', 'e', 's', 's', 'i', 'o', 'n', 'L', 'o', 'c', 'k', 'e', 'd', 1,
    4, 0, 10, 'R', 'e', 's', 't', 'o', 'c', 'k', 'D', 'a', 'y', 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE,
    0, 0,
};

CompoundTag *getRoutine(CompoundTag *root)
{
    return root ? dynamic_cast<CompoundTag *>(root->get(L"LceVillager114")) : nullptr;
}

bool isInvalid(byteArray bytes)
{
    std::unique_ptr<CompoundTag> result(NbtIo::decompress(bytes));
    return result == nullptr;
}

bool rejectsBrokenRecords()
{
    byte badType[] = {10, 0, 0, 12, 0, 0, 0};
    byte badName[] = {10, 0, 1, 0x80, 0};
    byte badList[] = {10, 0, 0, 9, 0, 0, 0, 0, 0, 0, 1, 0};
    byte largeArray[] = {10, 0, 0, 7, 0, 0, 0x7F, 0xFF, 0xFF, 0xFF, 0};
    std::vector<byte> deepRecord(65 * 4, 0);
    for (unsigned int depth = 0; depth < 65; ++depth) deepRecord[depth * 3] = 10;

    return isInvalid(byteArray(villagerRecord, sizeof(villagerRecord) - 1)) &&
        isInvalid(byteArray(badType, sizeof(badType))) && isInvalid(byteArray(badName, sizeof(badName))) &&
        isInvalid(byteArray(badList, sizeof(badList))) && isInvalid(byteArray(largeArray, sizeof(largeArray))) &&
        isInvalid(byteArray(deepRecord.data(), deepRecord.size()));
}

bool checkScalarEncoding()
{
    // A single field keeps the expected byte sequence independent of compound ordering.
    const byte expected[] = {10, 0, 0, 8, 0, 1, 'S', 0, 6, 'A', 0xC0, 0x80, 0xE2, 0x98, 0x83, 0};
    const wchar_t units[] = {L'A', L'\0', L'\x2603'};
    const std::wstring text(units, 3);
    CompoundTag source;
    source.putString(L"S", text);

    ByteArrayOutputStream output;
    DataOutputStream writer(&output);
    NbtIo::write(&source, &writer);
    const auto bytes = output.buf;
    if (output.size() != sizeof(expected) || std::memcmp(bytes.data, expected, sizeof(expected)) != 0) return false;
    std::unique_ptr<CompoundTag> decoded(NbtIo::decompress(byteArray(bytes.data, output.size())));
    return decoded != nullptr && decoded->getString(L"S") == text;
}

bool checkArraysAndScalars()
{
    byte bytes[] = {0x80, 0, 0xFF};
    int ints[] = {0x01020304, -42};
    CompoundTag root;
    root.putByteArray(L"Bytes", byteArray(bytes, 3));
    root.putIntArray(L"Ints", intArray(ints, 2));
    root.putIntArray(L"Empty", intArray());
    root.putFloat(L"Float", -1.25f);
    root.putDouble(L"Double", 2.125);

    const byteArray packed = NbtIo::compress(&root);
    const std::unique_ptr<byte[]> packedData(packed.data);
    std::unique_ptr<CompoundTag> decoded(NbtIo::decompress(packed));
    return decoded != nullptr && root.equals(decoded.get());
}

bool checkProgressBounds()
{
    CompoundTag legacy;
    const auto defaults = TradeProgress::readSaveData(legacy, true);
    if (defaults.experience != 0 || defaults.unlockedRanks != 0) return false;

    CompoundTag corrupt;
    TradeProgress::writeSaveData(corrupt, {200, 99});
    const auto limited = TradeProgress::readSaveData(corrupt, true);
    const auto noOffers = TradeProgress::readSaveData(corrupt, false);
    return limited.experience == 60 && limited.unlockedRanks == 5 && noOffers.unlockedRanks == 0;
}
}

const char *checkNbtCode(const File &file)
{
    std::unique_ptr<CompoundTag> record(NbtIo::decompress(byteArray(villagerRecord, sizeof(villagerRecord))));
    CompoundTag *routine = getRoutine(record.get());
    if (!routine || routine->getInt(L"Version") != 1 || !routine->getBoolean(L"ProfessionLocked") ||
        routine->getLong(L"RestockDay") != -2) return "Could not decode the TU18 villager NBT fixture";
    const auto progress = TradeProgress::readSaveData(*routine, true);
    if (progress.experience != 20 || progress.unlockedRanks != 3 || !checkProgressBounds()) {
        return "Villager trade progression save checks failed";
    }
    if (!checkScalarEncoding() || !checkArraysAndScalars()) return "NBT payload encoding or decoding changed";
    if (!rejectsBrokenRecords()) return "NBT reader accepted malformed data";

    CompoundTag serialized;
    auto *newRoutine = new CompoundTag();
    serialized.putCompound(L"LceVillager114", newRoutine);
    newRoutine->putInt(L"Version", routine->getInt(L"Version"));
    newRoutine->putBoolean(L"ProfessionLocked", routine->getBoolean(L"ProfessionLocked"));
    newRoutine->putLong(L"RestockDay", routine->getLong(L"RestockDay"));
    TradeProgress::writeSaveData(*newRoutine, progress);

    FileOutputStream output(file);
    NbtIo::writeCompressed(&serialized, &output);
    if (output.error() != 0) return "Could not write NBT through the file adapter";

    FileInputStream input(file);
    std::unique_ptr<CompoundTag> reloaded(NbtIo::readCompressed(&input));
    if (input.error() != 0 || !record->equals(reloaded.get())) {
        return "Villager NBT changed after a file round trip";
    }
    return nullptr;
}
