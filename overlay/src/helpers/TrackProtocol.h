#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <Utils.h>
#include <SHA256.h>

namespace track {
constexpr uint8_t Request = 0xe1;
constexpr uint8_t Version = 1;
constexpr uint8_t MaxRecords = 6;
constexpr uint8_t Position = 1;
constexpr uint8_t Sos = 2;
constexpr uint8_t HasFix = 1;
constexpr size_t TokenSize = 16;
constexpr size_t MacSize = 16;

// Little-endian on both supported MCUs. Random IDs make retransmits idempotent.
struct __attribute__((packed)) Record {
  uint8_t id[8];
  uint32_t timestamp;
  int32_t latitude;
  int32_t longitude;
  uint8_t kind;
  uint8_t flags;
};
static_assert(sizeof(Record) == 22, "Unexpected record layout");
constexpr size_t HeaderSize = 3;
constexpr size_t MaxBatchSize = HeaderSize + MaxRecords * sizeof(Record);

inline bool valid(const Record& record) {
  if (record.kind != Position && record.kind != Sos) return false;
  if (record.flags & ~HasFix) return false;
  if (!(record.flags & HasFix)) return record.kind == Sos;
  return record.timestamp >= 1700000000UL && record.latitude >= -90000000 &&
    record.latitude <= 90000000 && record.longitude >= -180000000 && record.longitude <= 180000000;
}

inline size_t encode(uint8_t* data, const Record* records, uint8_t count) {
  if (!count || count > MaxRecords) return 0;
  data[0] = Request; data[1] = Version; data[2] = count;
  memcpy(data + HeaderSize, records, count * sizeof(Record));
  return HeaderSize + count * sizeof(Record);
}

inline void mac(uint8_t* output, const uint8_t* data, size_t len, const uint8_t* key) {
  SHA256 hash;
  hash.resetHMAC(key, PUB_KEY_SIZE);
  hash.update(data, len);
  hash.finalizeHMAC(key, PUB_KEY_SIZE, output, MacSize);
}

inline bool checkMac(const uint8_t* data, size_t size, size_t len, const uint8_t* key) {
  if (size + MacSize > len) return false;
  for (size_t i = size + MacSize; i < len; ++i) if (data[i]) return false;
  uint8_t expected[MacSize]; mac(expected, data, size, key);
  uint8_t diff = 0;
  for (size_t i = 0; i < MacSize; ++i) diff |= expected[i] ^ data[size+i];
  return diff == 0;
}

inline size_t decode(const uint8_t* data, size_t len, Record* records, uint8_t& count, const uint8_t* key) {
  if (len < HeaderSize || data[0] != Request || data[1] != Version || !data[2] || data[2] > MaxRecords) return 0;
  count = data[2];
  size_t size = HeaderSize + count * sizeof(Record);
  if (!checkMac(data, size, len, key)) return 0;
  memcpy(records, data + HeaderSize, count * sizeof(Record));
  for (uint8_t i = 0; i < count; ++i) if (!valid(records[i])) return 0;
  return size;
}

inline void token(char* hex, const uint8_t* data, size_t size) {
  uint8_t digest[TokenSize];
  mesh::Utils::sha256(digest, sizeof(digest), data, size);
  mesh::Utils::toHex(hex, digest, sizeof(digest));
}
}
