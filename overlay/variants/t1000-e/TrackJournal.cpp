#ifdef MESHTALK_TRACKER
#include "TrackJournal.h"
#include "target.h"
#include "../../examples/companion_radio/MyMesh.h"
#include "../../examples/companion_radio/DataStore.h"

TrackJournal trackJournal;
static uint8_t gatewayKey[PUB_KEY_SIZE];
static bool haveGateway = false;

void TrackJournal::filename(int slot, char* name) { snprintf(name, 24, "/track%03d", slot); }

void TrackJournal::begin(DataStore& data) {
  store = &data;
  haveGateway = mesh::Utils::fromHex(gatewayKey, PUB_KEY_SIZE, MESHTALK_TRACK_GATEWAY);
  if (!store->getSecondaryFS()) return;
  for (int i = 0; i < Slots + SosSlots; ++i) {
    char name[24]; filename(i, name);
    if (!store->getSecondaryFS()->exists(name)) continue;
    File file = store->getSecondaryFS()->open(name, FILE_O_READ);
    if (!file) continue;
    track::Record record;
    if (file.read((uint8_t*)&record, sizeof(record)) == sizeof(record) && track::valid(record)) {
      slots[i].timestamp = record.timestamp;
      slots[i].count = min((unsigned long)track::MaxRecords, (unsigned long)(file.size() / sizeof(record)));
    }
    file.close();
  }
  nextSample = millis() + 60000;
  nextSend = millis() + 300000;
  Serial.printf("[Track] gateway=%s; journal ready\r\n", haveGateway ? "configured" : "invalid");
}

bool TrackJournal::isGateway(const uint8_t* key) const {
  return haveGateway && memcmp(key, gatewayKey, PUB_KEY_SIZE) == 0;
}

bool TrackJournal::gpsFix(track::Record& record) {
  auto* gps = sensors.getLocationProvider();
  if (!gps || strcmp(sensors.getSettingValue(0), "1") != 0 || !gps->isValid()) return false;
  uint32_t timestamp = gps->getTimestamp();
  if (timestamp < 1700000000UL) return false;
  if (!lastFix) { lastFix = timestamp; lastFixChange = 0; return false; }
  if (timestamp != lastFix) { lastFix = timestamp; lastFixChange = millis(); }
  if (!lastFixChange) return false;
  if (millis() - lastFixChange > 15000) return false;
  record.timestamp = timestamp;
  record.latitude = gps->getLatitude();
  record.longitude = gps->getLongitude();
  record.flags = track::HasFix;
  return track::valid(record);
}

bool TrackJournal::append(const track::Record& record, bool sos) {
  if (!store || !store->getSecondaryFS()) return false;
  // Reserve free filesystem space for contacts and prefs; never overwrite pending data.
  if (!sos && store->getStorageTotalKb() <= store->getStorageUsedKb() + 12) return false;
  int slot = sos ? -1 : active;
  if (slot == inflight || slot < 0 || slots[slot].count >= track::MaxRecords) {
    slot = -1;
    for (int i = sos ? Slots : 0; i < (sos ? Slots + SosSlots : Slots); ++i) {
      char name[24]; filename(i, name);
      if (!slots[i].count && !store->getSecondaryFS()->exists(name)) { slot = i; break; }
    }
  }
  if (slot < 0) return false;
  char name[24]; filename(slot, name);
  File file = store->getSecondaryFS()->open(name, FILE_O_WRITE);
  if (!file) return false;
  const size_t offset = slots[slot].count * sizeof(record);
  bool ok = file.size() == offset && file.seek(offset) && file.write((const uint8_t*)&record, sizeof(record)) == sizeof(record);
  file.close();
  if (!ok) { if (!sos) active = -1; return false; }
  File verify = store->getSecondaryFS()->open(name, FILE_O_READ);
  track::Record copy;
  ok = verify && verify.seek(offset) && verify.read((uint8_t*)&copy, sizeof(copy)) == sizeof(copy) && memcmp(&copy, &record, sizeof(copy)) == 0;
  if (verify) verify.close();
  if (!ok) return false;
  if (!slots[slot].count) slots[slot].timestamp = record.timestamp;
  slots[slot].count++;
  if (!sos) active = slot;
  return true;
}

int TrackJournal::oldest(bool sos) {
  int chosen = -1;
  for (int i = sos ? Slots : 0; i < (sos ? Slots + SosSlots : Slots); ++i) {
    if (slots[i].count && (chosen < 0 || slots[i].timestamp < slots[chosen].timestamp)) chosen = i;
  }
  return chosen;
}

bool TrackJournal::sos(MyMesh& mesh, uint32_t* ackId) {
  track::Record record = {};
  mesh.getRNG()->random(record.id, sizeof(record.id));
  record.kind = track::Sos;
  if (!gpsFix(record)) { record.flags = 0; record.timestamp = 0; record.latitude = 0; record.longitude = 0; }
  if (!append(record, true)) { Serial.println("[Track] SOS storage failed"); return false; }
  if (ackId) memcpy(ackId, record.id, sizeof(*ackId));
  nextSosSend = millis();
  return true;
}

void TrackJournal::loop(MyMesh& mesh) {
  if (!store || !haveGateway) return;
  uint32_t now = millis();
  if ((int32_t)(now - nextFixCheck) >= 0) {
    nextFixCheck = now + 1000;
    track::Record fix = {}; fix.kind = track::Position;
    gpsFix(fix);
  }
  if ((int32_t)(now - nextSample) >= 0) {
    nextSample = now + 60000;
    track::Record record = {};
    record.kind = track::Position;
    if (gpsFix(record)) {
      mesh.getRNG()->random(record.id, sizeof(record.id));
      if (!append(record, false)) Serial.println("[Track] journal full or unavailable");
    }
  }
  int slot = oldest(true);
  bool urgent = slot >= 0;
  if (urgent) {
    if ((int32_t)(now - nextSosSend) < 0) return;
    nextSosSend = now + 60000;
  } else {
    if ((int32_t)(now - nextSend) < 0) return;
    slot = oldest(false);
    if (slot < 0) { nextSend = now + 60000; return; }
    nextSend = now + backoff;
    backoff = backoff >= 450000 ? 900000 : backoff * 2;
  }
  auto* contact = mesh.lookupContactByPubKey(gatewayKey, PUB_KEY_SIZE);
  if (!contact) { Serial.println("[Track] gateway contact missing; queue retained"); return; }
  char name[24]; filename(slot, name);
  File file = store->getSecondaryFS()->open(name, FILE_O_READ);
  if (!file) return;
  track::Record records[track::MaxRecords];
  uint8_t count = slots[slot].count;
  bool ok = file.read((uint8_t*)records, count * sizeof(track::Record)) == count * sizeof(track::Record);
  file.close();
  if (!ok) return;
  uint8_t batch[track::MaxBatchSize + track::MacSize];
  size_t size = track::encode(batch, records, count);
  if (!size) return;
  uint32_t tag, timeout;
  // Reuse learned route; every third retry rediscovers it through a flood.
  static uint8_t attempts = 0;
  ContactInfo dest = *contact;
  if (++attempts % 3 == 0) dest.out_path_len = OUT_PATH_UNKNOWN;
  track::mac(batch + size, batch, size, dest.getSharedSecret(mesh.self_id));
  if (mesh.sendRequest(dest, batch, size + track::MacSize, tag, timeout) == MSG_SEND_FAILED) return;
  inflight = slot;
  if (active == slot) active = -1;
  track::token(expectedToken, batch, size);
  Serial.printf("[Track] %s %u point(s) sent; waiting for storage ACK\r\n", urgent ? "SOS" : "route", count);
}

bool TrackJournal::acknowledge(const uint8_t* data, size_t len, const uint8_t* secret, uint32_t& sosAckId) {
  sosAckId = 0;
  if (len < 4 + 2 + track::TokenSize || data[4] != track::Request || data[5] != track::Version) return false;
  if (!track::checkMac(data, 4 + 2 + track::TokenSize, len, secret)) return true;
  char token[33]; mesh::Utils::toHex(token, data + 6, track::TokenSize);
  if (inflight < 0 || strcmp(token, expectedToken) != 0) return true;
  char name[24]; filename(inflight, name);
  if (inflight >= Slots) {
    File file = store->getSecondaryFS()->open(name, FILE_O_READ);
    track::Record record;
    if (file && file.read((uint8_t*)&record, sizeof(record)) == sizeof(record)) memcpy(&sosAckId, record.id, sizeof(sosAckId));
    if (file) file.close();
  }
  if (!store->getSecondaryFS()->remove(name)) { sosAckId = 0; return true; }
  bool wasSos = inflight >= Slots;
  slots[inflight] = {};
  inflight = -1;
  expectedToken[0] = 0;
  backoff = 60000;
  nextSend = millis() + (oldest(false) >= 0 ? 60000 : 300000);
  nextSosSend = millis() + 60000;
  Serial.println(wasSos ? "[Track] SOS stored on server" : "[Track] route points stored on server");
  return true;
}
#endif
