#pragma once

#include <Arduino.h>   // needed for PlatformIO
#include <Mesh.h>
#include <helpers/IdentityStore.h>

#define PERM_ACL_ROLE_MASK     3   // lower 2 bits
#define PERM_ACL_GUEST         0
#define PERM_ACL_READ_ONLY     1
#define PERM_ACL_READ_WRITE    2
#define PERM_ACL_ADMIN         3

#define OUT_PATH_UNKNOWN  0xFF

struct ClientInfo {
  mesh::Identity id;
  uint8_t permissions;
  uint8_t out_path_len;
  uint8_t out_path[MAX_PATH_SIZE];
  uint8_t shared_secret[PUB_KEY_SIZE];
  uint32_t last_timestamp;   // by THEIR clock  (transient)
  uint32_t last_req_timestamp;
  uint32_t last_activity;    // by OUR clock    (transient)
  bool shared_login;         // logged in with a guest or read-only password, never saved (transient)
  union  {
    struct {
      uint32_t sync_since;  // sync messages SINCE this timestamp (by OUR clock)
      uint32_t pending_ack;
      uint32_t push_post_timestamp;
      unsigned long ack_timeout;
      uint8_t  push_failures;
    } room;
    struct {
      uint32_t expiry_timestamp;  // epoch seconds
      uint32_t push_tag;
      uint16_t scope_region_id;  // scope to use when sending telemetry to this client/subscriber
      uint8_t  min_deltas_len;
      uint8_t  min_deltas[14];  // LPP encoded
      uint8_t  prev_telem[14];  // LPP encoded
    } sensor;
  } extra;
  
  bool isAdmin() const { return (permissions & PERM_ACL_ROLE_MASK) == PERM_ACL_ADMIN; }

  // Compare only the fields written to /s_contacts. Transient bookkeeping
  // (last_timestamp, last_activity, etc.) must not trigger an ACL rewrite.
  bool hasSamePersistedState(const ClientInfo& other) const {
    return memcmp(id.pub_key, other.id.pub_key, sizeof(id.pub_key)) == 0 &&
           permissions == other.permissions &&
           shared_login == other.shared_login &&
           extra.room.sync_since == other.extra.room.sync_since &&
           out_path_len == other.out_path_len &&
           memcmp(out_path, other.out_path, sizeof(out_path)) == 0 &&
           memcmp(shared_secret, other.shared_secret, sizeof(shared_secret)) == 0;
  }

  // True when a periodic telemetry push should target this client at `now`.
  // The caller supplies region_exists because that lookup needs the RegionMap.
  bool isUsableTelemetrySubscriber(uint32_t now, bool region_exists) const {
    if (permissions == 0 || extra.sensor.scope_region_id == 0 || extra.sensor.min_deltas_len == 0) {
      return false;
    }
    if (now > extra.sensor.expiry_timestamp) return false;  // subscription expired
    return region_exists;
  }
};

#ifndef MAX_CLIENTS
  #define MAX_CLIENTS           32
#endif

class ClientACL {
  FILESYSTEM* _fs;
  ClientInfo clients[MAX_CLIENTS];
  int num_clients;

public:
  ClientACL() { 
    memset(clients, 0, sizeof(clients));
    num_clients = 0;
  }
  void load(FILESYSTEM* _fs, const mesh::LocalIdentity& self_id);
  void save(FILESYSTEM* _fs, bool (*filter)(ClientInfo*)=NULL);
  bool clear();

  ClientInfo* getClient(const uint8_t* pubkey, int key_len);
  ClientInfo* putClient(const mesh::Identity& id, uint8_t init_perms, bool shared_login=false);  // returns NULL if table is full and all entries are admins (or saved, if shared_login)
  bool applyPermissions(const mesh::LocalIdentity& self_id, const uint8_t* pubkey, int key_len, uint8_t perms);

  // A login only needs to schedule an ACL save when it came through the
  // persistent admin password and changed the state written to /s_contacts.
  static bool shouldSaveAfterLogin(bool admin_password_login, const ClientInfo& before, const ClientInfo& after) {
    return admin_password_login && !before.hasSamePersistedState(after);
  }

  int getNumClients() const { return num_clients; }
  ClientInfo* getClientByIdx(int idx) { return &clients[idx]; }
};
