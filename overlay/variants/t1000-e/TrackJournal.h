#pragma once
#ifdef MESHTALK_TRACKER
#include <helpers/TrackProtocol.h>
class MyMesh;
class DataStore;
class TrackJournal {
  static constexpr int Slots = 192;
  static constexpr int SosSlots = 8;
  struct Slot { uint32_t timestamp; uint8_t count; };
  Slot slots[Slots + SosSlots] = {};
  DataStore* store = nullptr;
  int active = -1, inflight = -1;
  uint32_t nextSample = 0, nextSend = 0, nextSosSend = 0;
  uint32_t lastFix = 0, lastFixChange = 0;
  uint32_t backoff = 60000;
  char expectedToken[33] = {};
  uint32_t nextFixCheck = 0;
  bool gpsFix(track::Record& record);
  void filename(int slot, char* name);
  bool append(const track::Record& record, bool sos);
  int oldest(bool sos);
public:
  void begin(DataStore& data);
  void loop(MyMesh& mesh);
  bool sos(MyMesh& mesh, uint32_t* ackId = nullptr);
  bool acknowledge(const uint8_t* data, size_t len, const uint8_t* secret, uint32_t& sosAckId);
  bool isGateway(const uint8_t* key) const;
};
extern TrackJournal trackJournal;
#endif
