#include <gtest/gtest.h>

#include "ForwardFilter.h"
#include "RepeaterPrefsPolicy.h"
#include "helpers/radiolib/RadioStatePolicy.h"
#include "helpers/radiolib/ReceiverRecoveryPolicy.h"
#include "ChannelMatch.h"
#include "CliParse.h"

using namespace mesh;

TEST(RadioMaintenancePolicy, ReservesOnlyIdleOrQuietReceiveState) {
  for (uint16_t state = 0; state <= UINT8_MAX; state++) {
    bool expected = state == radio_state::IDLE || state == radio_state::RX;
    EXPECT_EQ(radio_state::canBeginMaintenance(state), expected) << state;
  }
}

TEST(RadioMaintenancePolicy, PreservesInterruptWhenCancellingOrFinishing) {
  EXPECT_TRUE(radio_state::isMaintenance(radio_state::MAINTENANCE));
  EXPECT_TRUE(radio_state::isMaintenance(radio_state::MAINTENANCE | radio_state::INT_READY));
  EXPECT_FALSE(radio_state::isMaintenance(radio_state::RX | radio_state::INT_READY));

  EXPECT_EQ(radio_state::preserveRxDone(radio_state::MAINTENANCE, false),
            radio_state::MAINTENANCE);
  EXPECT_EQ(radio_state::preserveRxDone(radio_state::MAINTENANCE, true),
            radio_state::MAINTENANCE | radio_state::INT_READY);
  EXPECT_EQ(radio_state::cancelMaintenance(radio_state::MAINTENANCE, radio_state::RX),
            radio_state::RX);
  EXPECT_EQ(radio_state::cancelMaintenance(radio_state::MAINTENANCE | radio_state::INT_READY,
                                           radio_state::RX),
            radio_state::RX | radio_state::INT_READY);
  EXPECT_EQ(radio_state::finishMaintenancePreservingRx(radio_state::MAINTENANCE), radio_state::IDLE);
  EXPECT_EQ(radio_state::finishMaintenancePreservingRx(radio_state::MAINTENANCE | radio_state::INT_READY),
            radio_state::INT_READY);
}

TEST(RadioMaintenancePolicy, CompletionPoliciesTreatPendingRxDifferently) {
  uint8_t pending = radio_state::MAINTENANCE | radio_state::INT_READY;
  EXPECT_EQ(radio_state::finishMaintenancePreservingRx(pending), radio_state::INT_READY);
  EXPECT_EQ(radio_state::finishMaintenanceDiscardingRx(pending), radio_state::IDLE);
}

TEST(RadioMaintenancePolicy, CancelsForSoftwareOrHardwareReceiveState) {
  EXPECT_TRUE(radio_state::isIrqAsserted(1));
  EXPECT_FALSE(radio_state::isIrqAsserted(0));
  EXPECT_FALSE(radio_state::isIrqAsserted(-1));

  EXPECT_FALSE(radio_state::shouldCancelMaintenance(radio_state::MAINTENANCE, false, false));
  EXPECT_TRUE(radio_state::shouldCancelMaintenance(radio_state::MAINTENANCE, true, false));
  EXPECT_TRUE(radio_state::shouldCancelMaintenance(radio_state::MAINTENANCE, false, true));
  EXPECT_TRUE(radio_state::shouldCancelMaintenance(
      radio_state::MAINTENANCE | radio_state::INT_READY, false, false));
}

TEST(RadioMaintenancePolicy, ResumesOnlyWithoutPendingInterrupt) {
  uint8_t finished = radio_state::finishMaintenancePreservingRx(radio_state::MAINTENANCE);
  EXPECT_TRUE(radio_state::shouldResumeReceive(finished));
  EXPECT_EQ(radio_state::receiveStarted(finished), radio_state::RX);

  finished = radio_state::finishMaintenancePreservingRx(radio_state::MAINTENANCE |
                                             radio_state::INT_READY);
  EXPECT_FALSE(radio_state::shouldResumeReceive(finished));
  EXPECT_EQ(radio_state::receiveStarted(finished), radio_state::INT_READY);
}

TEST(RadioMaintenancePolicy, CompletionPoliciesTreatPendingRxDifferently) {
  uint8_t pending = radio_state::MAINTENANCE | radio_state::INT_READY;

  uint8_t preserved = radio_state::finishMaintenancePreservingRx(pending);
  EXPECT_EQ(preserved, radio_state::INT_READY);
  EXPECT_FALSE(radio_state::shouldResumeReceive(preserved));
  EXPECT_EQ(radio_state::receiveStarted(preserved), radio_state::INT_READY);

  uint8_t discarded = radio_state::finishMaintenanceDiscardingRx(pending);
  EXPECT_EQ(discarded, radio_state::IDLE);
  EXPECT_TRUE(radio_state::shouldResumeReceive(discarded));
  EXPECT_EQ(radio_state::receiveStarted(discarded), radio_state::RX);
}

TEST(ReceiverRecoveryPolicy, RequiresTwoStoppedModeReads) {
  EXPECT_FALSE(radio_recovery::stoppedReceiverConfirmed(false, false));
  EXPECT_FALSE(radio_recovery::stoppedReceiverConfirmed(false, true));
  EXPECT_FALSE(radio_recovery::stoppedReceiverConfirmed(true, false));
  EXPECT_TRUE(radio_recovery::stoppedReceiverConfirmed(true, true));
}

static Packet packet(uint8_t route, uint8_t type, uint8_t hash_size = 1, uint8_t hops = 0) {
  Packet p{};
  p.header = route | (type << PH_TYPE_SHIFT);
  p.setPathHashSizeAndCount(hash_size, hops);
  return p;
}

TEST(SaveMeshFilter, DisabledFiltersDropNothing) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t type = 0; type <= 0x0F; type++) {
      Packet p = packet(route, type, 1, 2);
      EXPECT_FALSE(savemesh::shouldDropOneByte(&p, false));
      EXPECT_FALSE(savemesh::shouldDropData(&p, false));
    }
  }
}

TEST(SaveMeshFilter, ZeroHopOneByteFloodsAreDropped) {
  for (uint8_t route : {ROUTE_TYPE_FLOOD, ROUTE_TYPE_TRANSPORT_FLOOD}) {
    for (uint8_t type : {PAYLOAD_TYPE_GRP_TXT, PAYLOAD_TYPE_TXT_MSG, PAYLOAD_TYPE_ANON_REQ,
                         PAYLOAD_TYPE_ADVERT, PAYLOAD_TYPE_REQ, PAYLOAD_TYPE_ACK, PAYLOAD_TYPE_PATH}) {
      Packet p = packet(route, type, 1, 0);
      EXPECT_TRUE(savemesh::shouldDropOneByte(&p, true)) << (int)route << "/" << (int)type;
      EXPECT_FALSE(savemesh::shouldDropOneByte(&p, false));
    }
  }
}

TEST(SaveMeshFilter, ZeroHopTwoAndThreeByteFloodsPass) {
  for (uint8_t route : {ROUTE_TYPE_FLOOD, ROUTE_TYPE_TRANSPORT_FLOOD}) {
    for (uint8_t hash_size : {2, 3}) {
      for (uint8_t type : {PAYLOAD_TYPE_GRP_TXT, PAYLOAD_TYPE_TXT_MSG, PAYLOAD_TYPE_ANON_REQ,
                           PAYLOAD_TYPE_ADVERT}) {
        Packet p = packet(route, type, hash_size, 0);
        EXPECT_EQ(p.path_len, hash_size == 2 ? 0x40 : 0x80);
        EXPECT_FALSE(savemesh::shouldDropOneByte(&p, true)) << (int)route << "/" << (int)type;
      }
    }
  }
}

TEST(SaveMeshFilter, ZeroHopDirectPacketsAreNotJudged) {
  // sendZeroHop always writes path_len 0, so the size bits carry no information.
  for (uint8_t route : {ROUTE_TYPE_DIRECT, ROUTE_TYPE_TRANSPORT_DIRECT}) {
    for (uint8_t type : {PAYLOAD_TYPE_REQ, PAYLOAD_TYPE_TXT_MSG, PAYLOAD_TYPE_ADVERT,
                         PAYLOAD_TYPE_GRP_TXT, PAYLOAD_TYPE_ACK, PAYLOAD_TYPE_PATH}) {
      Packet p = packet(route, type, 1, 0);
      EXPECT_EQ(p.path_len, 0);
      EXPECT_FALSE(savemesh::shouldDropOneByte(&p, true)) << (int)route << "/" << (int)type;
    }
  }
}

TEST(SaveMeshFilter, OneByteDropsFloodAndDirectWithAPath) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t hops : {1, 2, 63}) {
      Packet p = packet(route, PAYLOAD_TYPE_TXT_MSG, 1, hops);
      EXPECT_TRUE(savemesh::shouldDropOneByte(&p, true)) << (int)route << " hops " << (int)hops;
    }
  }
}

TEST(SaveMeshFilter, TwoAndThreeByteHashesPass) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t hash_size : {2, 3}) {
      for (uint8_t hops : {0, 1, 20}) {
        for (uint8_t type : {PAYLOAD_TYPE_GRP_TXT, PAYLOAD_TYPE_TXT_MSG, PAYLOAD_TYPE_ADVERT}) {
          Packet p = packet(route, type, hash_size, hops);
          EXPECT_FALSE(savemesh::shouldDropOneByte(&p, true));
          EXPECT_FALSE(savemesh::shouldDropData(&p, true));
        }
      }
    }
  }
}

TEST(SaveMeshFilter, OneByteLoginRequestsAreDropped) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    Packet p = packet(route, PAYLOAD_TYPE_ANON_REQ, 1, 3);
    EXPECT_TRUE(savemesh::shouldDropOneByte(&p, true));
    EXPECT_FALSE(savemesh::shouldDropData(&p, true));
    Packet two = packet(route, PAYLOAD_TYPE_ANON_REQ, 2, 3);
    EXPECT_FALSE(savemesh::shouldDropOneByte(&two, true));
  }
}

TEST(SaveMeshFilter, NoPayloadTypeIsExemptFromOneByte) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t type = 0; type <= 0x0F; type++) {
      if (type == PAYLOAD_TYPE_TRACE) continue;  // never dropped, see TraceIsNeverDropped
      Packet p = packet(route, type, 1, 2);
      EXPECT_TRUE(savemesh::shouldDropOneByte(&p, true)) << (int)route << "/" << (int)type;
    }
  }
}

static Packet tracePacket(uint8_t route, uint8_t flags, uint8_t hops, uint8_t hash_size) {
  Packet p = packet(route, PAYLOAD_TYPE_TRACE, hash_size, hops);
  memset(p.payload, 0xFF, sizeof(p.payload));
  p.payload[8] = flags;
  p.payload_len = 9;
  return p;
}

TEST(SaveMeshFilter, TraceIsNeverDropped) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t flags : {0x00, 0x01, 0x02, 0x03, 0x04, 0xFC, 0xFD}) {
      for (uint8_t hash_size = 1; hash_size <= 3; hash_size++) {
        for (uint8_t hops : {0, 1, 2, 5}) {
          Packet p = tracePacket(route, flags, hops, hash_size);
          EXPECT_FALSE(savemesh::shouldDropOneByte(&p, true)) << (int)flags;
          EXPECT_FALSE(savemesh::shouldDropOneByte(&p, false));
        }
      }
    }
  }
}

TEST(SaveMeshFilter, GroupDataDroppedInFloodAndDirectAtAnyHashSize) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t hash_size = 1; hash_size <= 3; hash_size++) {
      for (uint8_t hops : {0, 2}) {
        Packet p = packet(route, PAYLOAD_TYPE_GRP_DATA, hash_size, hops);
        EXPECT_TRUE(savemesh::shouldDropData(&p, true));
      }
    }
  }
}

TEST(SaveMeshFilter, DataDropsExactlyConfiguredPayloadTypes) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    for (uint8_t type = 0; type <= 0x0F; type++) {
      Packet p = packet(route, type, 2, 1);
      bool expected = type == PAYLOAD_TYPE_GRP_DATA || (type >= 0x0C && type <= 0x0F);
      EXPECT_EQ(savemesh::shouldDropData(&p, true), expected) << (int)route << "/" << (int)type;
    }
  }
}

TEST(SaveMeshFilter, ReservedAndRawCustomStillDroppedWithOneByteExemptions) {
  for (uint8_t type : {0x0C, 0x0D, 0x0E, (int)PAYLOAD_TYPE_RAW_CUSTOM}) {
    Packet p = packet(ROUTE_TYPE_FLOOD, type, 2, 1);
    EXPECT_TRUE(savemesh::shouldDropData(&p, true));
  }
}

struct TestPrefs {
  uint8_t path_hash_mode;
  uint8_t multi_acks;
  uint8_t loop_detect;
  uint8_t advert_interval;
  uint8_t flood_advert_interval;
  uint8_t agc_reset_interval = 0;
  uint8_t powersaving_enabled = 0;
  uint8_t cr = 0;
};

TEST(RepeaterPrefsPolicy, LeavesAllowedValuesUnchanged) {
  TestPrefs two_byte{1, 1, 1, 0, 47};
  EXPECT_FALSE(savemesh::repair(two_byte));
  TestPrefs three_byte{2, 1, 3, 0, 168};
  EXPECT_FALSE(savemesh::repair(three_byte));
  TestPrefs flood_adverts_disabled{1, 1, 1, 0, 0};
  EXPECT_FALSE(savemesh::repair(flood_adverts_disabled));
}

TEST(RepeaterPrefsPolicy, RepairsEveryStoredByteValue) {
  const TestPrefs base{1, 1, 1, 0, 47};
  for (uint16_t value = 0; value <= UINT8_MAX; value++) {
    TestPrefs p = base;
    p.path_hash_mode = value;
    savemesh::repair(p);
    EXPECT_EQ(p.path_hash_mode, value < 1 ? 1 : value > 2 ? 2 : value);

    p = base;
    p.multi_acks = value;
    savemesh::repair(p);
    EXPECT_EQ(p.multi_acks, 1);

    p = base;
    p.loop_detect = value;
    savemesh::repair(p);
    EXPECT_EQ(p.loop_detect, value < 1 ? 1 : value > 3 ? 3 : value);

    p = base;
    p.advert_interval = value;
    savemesh::repair(p);
    EXPECT_EQ(p.advert_interval, 0);

    p = base;
    p.flood_advert_interval = value;
    savemesh::repair(p);
    EXPECT_EQ(p.flood_advert_interval, value == 0 ? 0 : value < 47 ? 47 : value > 168 ? 168 : value);
  }
}

TEST(RepeaterPrefsPolicy, FreshDefaultsUseCr8AndUniversal500SecondAgcReset) {
  TestPrefs p{};
  savemesh::applyDefaults(p);   // deliberately independent of the configured radio family
  EXPECT_EQ(savemesh::DEFAULT_LORA_CR, 8);
  EXPECT_EQ(p.path_hash_mode, 1);
  EXPECT_EQ(p.multi_acks, 1);
  EXPECT_EQ(p.loop_detect, 1);
  EXPECT_EQ(p.advert_interval, 0);
  EXPECT_EQ(p.flood_advert_interval, 49);
  EXPECT_EQ(p.agc_reset_interval * 4, 500);
  EXPECT_FALSE(savemesh::repair(p));
}

TEST(RepeaterPrefsPolicy, RepairDoesNotReplaceSavedCodingRate) {
  for (uint8_t saved_cr : {5, 6, 7, 8}) {
    TestPrefs p{1, 1, 1, 0, 49};
    p.cr = saved_cr;
    EXPECT_FALSE(savemesh::repair(p));
    EXPECT_EQ(p.cr, saved_cr);
  }
}

TEST(RepeaterPrefsPolicy, PowersavingDefaultsOnForSupportedNonBridgeBuilds) {
  EXPECT_TRUE(savemesh::powersavingDefault(true, false));
  EXPECT_FALSE(savemesh::powersavingDefault(true, true));
  EXPECT_FALSE(savemesh::powersavingDefault(false, false));
  EXPECT_FALSE(savemesh::powersavingDefault(false, true));
}

TEST(RepeaterPrefsPolicy, RepairPreservesSavedAgcAndPowersavingValues) {
  for (uint16_t value = 0; value <= UINT8_MAX; value++) {
    TestPrefs p{1, 1, 1, 0, 49, (uint8_t)value, (uint8_t)(value & 1), 7};
    uint8_t saved_powersaving = p.powersaving_enabled;
    EXPECT_FALSE(savemesh::repair(p));
    EXPECT_EQ(p.agc_reset_interval, value);
    EXPECT_EQ(p.powersaving_enabled, saved_powersaving);
    EXPECT_EQ(p.cr, 7);
  }
}

static Packet publicPacket(const uint8_t* bytes, size_t len, uint8_t type = PAYLOAD_TYPE_GRP_TXT) {
  Packet p = packet(ROUTE_TYPE_FLOOD, type);
  memcpy(p.payload, bytes, len);
  p.payload_len = len;
  return p;
}

TEST(PublicChannelFilter, MatchesFixedRealHmacVectors) {
  // HMAC-SHA256, truncated to two bytes, with the zero-padded Public key.
  const uint8_t one_block[] = {
    0x11, 0x47, 0x0c,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
  };
  const uint8_t two_blocks[] = {
    0x11, 0x50, 0x30,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
  };
  Packet p1 = publicPacket(one_block, sizeof(one_block));
  Packet p2 = publicPacket(two_blocks, sizeof(two_blocks), PAYLOAD_TYPE_GRP_DATA);
  EXPECT_TRUE(isPublicChannelPacket(&p1));
  EXPECT_TRUE(isPublicChannelPacket(&p2));
}

TEST(PublicChannelFilter, RejectsWrongMacHashTypeAndLengths) {
  const uint8_t valid[] = {
    0x11, 0x47, 0x0c,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
  };
  Packet p = publicPacket(valid, sizeof(valid));

  p.payload[1] ^= 1;
  EXPECT_FALSE(isPublicChannelPacket(&p));
  p.payload[1] ^= 1;

  p.payload[0] = 0x12;
  EXPECT_FALSE(isPublicChannelPacket(&p));
  p.payload[0] = 0x11;

  p.header = ROUTE_TYPE_FLOOD | (PAYLOAD_TYPE_TXT_MSG << PH_TYPE_SHIFT);
  EXPECT_FALSE(isPublicChannelPacket(&p));

  p.header = ROUTE_TYPE_FLOOD | (PAYLOAD_TYPE_GRP_TXT << PH_TYPE_SHIFT);
  for (uint8_t len = 0; len < sizeof(valid); len++) {
    p.payload_len = len;
    EXPECT_FALSE(isPublicChannelPacket(&p));
  }

  p.payload_len = sizeof(valid) + 1;
  EXPECT_FALSE(isPublicChannelPacket(&p));
}

TEST(PublicChannelFilter, RouteDoesNotChangeChannelIdentity) {
  const uint8_t valid[] = {
    0x11, 0x47, 0x0c,
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
  };
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    Packet p = publicPacket(valid, sizeof(valid));
    p.header = route | (PAYLOAD_TYPE_GRP_TXT << PH_TYPE_SHIFT);
    EXPECT_TRUE(isPublicChannelPacket(&p));
  }
}

// ── CLI parsing ─────────────────────────────────────────────────────────────

TEST(CliParse, ParseOnOffAcceptsCaseAndTrailingBlanks) {
  uint8_t v = 7;
  for (const char* on : {"on", "ON", "On", "on ", "on  ", "on\r", "on\r\n", "on\t"}) {
    v = 7;
    EXPECT_TRUE(savemesh::parseOnOff(on, &v)) << "'" << on << "'";
    EXPECT_EQ(v, 1) << "'" << on << "'";
  }
  for (const char* off : {"off", "OFF", "Off", "off ", "off\r\n"}) {
    v = 7;
    EXPECT_TRUE(savemesh::parseOnOff(off, &v)) << "'" << off << "'";
    EXPECT_EQ(v, 0) << "'" << off << "'";
  }
}

TEST(CliParse, ParseOnOffRejectsEverythingElse) {
  uint8_t v = 7;
  for (const char* bad : {"", " ", "1", "0", "yes", "no", "onn", "o", "of", "offf",
                          "on x", "on,", "true", "enable", "ofF!", "\r"}) {
    EXPECT_FALSE(savemesh::parseOnOff(bad, &v)) << "'" << bad << "'";
    EXPECT_EQ(v, 7) << "value must be untouched for '" << bad << "'";
  }
}

TEST(CliParse, ParseUnsignedIsStrict) {
  uint16_t v = 999;
  EXPECT_TRUE(savemesh::parseUnsigned("0", &v));     EXPECT_EQ(v, 0);
  EXPECT_TRUE(savemesh::parseUnsigned("47", &v));    EXPECT_EQ(v, 47);
  EXPECT_TRUE(savemesh::parseUnsigned("168  ", &v)); EXPECT_EQ(v, 168);
  EXPECT_TRUE(savemesh::parseUnsigned("65535", &v)); EXPECT_EQ(v, 65535);
  for (const char* bad : {"", " ", "abc", "-1", "+1", "1x", "1 2", "0x10", "65536", "99999999999999"}) {
    EXPECT_FALSE(savemesh::parseUnsigned(bad, &v)) << "'" << bad << "'";
  }
}

TEST(CliParse, MatchCommandRequiresWholeName) {
  const char* arg = nullptr;
  EXPECT_TRUE(savemesh::matchCommand("set multi.acks 1", "set multi.acks", &arg));
  EXPECT_STREQ(arg, "1");
  EXPECT_TRUE(savemesh::matchCommand("set multi.acks", "set multi.acks", &arg));
  EXPECT_STREQ(arg, "");
  EXPECT_FALSE(savemesh::matchCommand("set multi.acksx 1", "set multi.acks", &arg));
  EXPECT_FALSE(savemesh::matchCommand("xset multi.acks 1", "set multi.acks", &arg));
  EXPECT_FALSE(savemesh::matchCommand("set multi", "set multi.acks", &arg));
  EXPECT_FALSE(savemesh::matchCommand("set advert.intervalx 0", "set advert.interval", &arg));
}

TEST(CliParse, MatchesValueRequiresWholeWord) {
  EXPECT_TRUE(savemesh::matchesValue("minimal", "minimal"));
  EXPECT_TRUE(savemesh::matchesValue("minimal  ", "minimal"));
  EXPECT_FALSE(savemesh::matchesValue("minimal-junk", "minimal"));
  EXPECT_FALSE(savemesh::matchesValue("minimalx", "minimal"));
  EXPECT_FALSE(savemesh::matchesValue("min", "minimal"));
  EXPECT_FALSE(savemesh::matchesValue("", "strict"));
}

TEST(SaveMeshFilter, ReceiveAnonReqZeroPathPassesDirectDropsFlood) {
  for (uint8_t route : {ROUTE_TYPE_DIRECT, ROUTE_TYPE_TRANSPORT_DIRECT}) {
    Packet p = packet(route, PAYLOAD_TYPE_ANON_REQ, 1, 0);
    EXPECT_EQ(p.path_len, 0x00);
    EXPECT_FALSE(savemesh::shouldDropOnReceive(&p, true, true));
  }
  for (uint8_t route : {ROUTE_TYPE_FLOOD, ROUTE_TYPE_TRANSPORT_FLOOD}) {
    Packet p = packet(route, PAYLOAD_TYPE_ANON_REQ, 1, 0);
    EXPECT_EQ(p.path_len, 0x00);
    EXPECT_TRUE(savemesh::shouldDropOnReceive(&p, true, true));
    EXPECT_FALSE(savemesh::shouldDropOnReceive(&p, false, true));
  }
}

TEST(SaveMeshFilter, ReceiveMatrix) {
  for (uint8_t route = 0; route <= ROUTE_TYPE_TRANSPORT_DIRECT; route++) {
    bool flood = route == ROUTE_TYPE_FLOOD || route == ROUTE_TYPE_TRANSPORT_FLOOD;
    for (uint8_t size = 1; size <= 3; size++) {
      for (uint8_t hops : {0, 1, 5}) {
        for (uint8_t type = 0; type <= 0x0F; type++) {
          Packet p = packet(route, type, size, hops);
          bool one = size == 1 && type != PAYLOAD_TYPE_TRACE && (flood || hops > 0);
          bool data = type == PAYLOAD_TYPE_GRP_DATA || type >= 0x0C;
          for (bool f1 : {false, true}) {
            for (bool fd : {false, true}) {
              bool expect = (f1 && one) || (fd && data);
              EXPECT_EQ(savemesh::shouldDropOnReceive(&p, f1, fd), expect)
                  << (int)route << "/" << (int)size << "/" << (int)hops << "/" << (int)type
                  << "/" << f1 << fd;
            }
          }
        }
      }
    }
  }
}

TEST(SaveMeshFilter, ReplyHashSize) {
  for (uint8_t requested = 1; requested <= 3; requested++) {
    for (uint8_t mode = 0; mode <= 2; mode++) {
      uint8_t own = mode + 1;
      uint8_t expect = requested > own ? requested : own;
      EXPECT_EQ(savemesh::replyHashSize(requested, mode), expect) << (int)requested << "/" << (int)mode;
    }
  }
  EXPECT_EQ(savemesh::replyHashSize(1, 1), 2);   // zero-hop direct request on a 2-byte repeater
  EXPECT_EQ(savemesh::replyHashSize(3, 1), 3);   // larger request size is kept
  EXPECT_EQ(savemesh::replyHashSize(0, 0), 1);
  EXPECT_EQ(savemesh::replyHashSize(9, 9), 3);
}

TEST(CliParse, FilterLedCommand) {
  const char* arg;
  uint8_t v = 9;
  EXPECT_TRUE(savemesh::matchCommand("filter led", "filter led", &arg));
  EXPECT_STREQ(arg, "");
  EXPECT_TRUE(savemesh::matchCommand("filter led on", "filter led", &arg));
  EXPECT_TRUE(savemesh::parseOnOff(arg, &v));
  EXPECT_EQ(v, 1);
  EXPECT_TRUE(savemesh::matchCommand("filter led  ON", "filter led", &arg));
  EXPECT_TRUE(savemesh::parseOnOff(arg, &v));
  EXPECT_EQ(v, 1);
  EXPECT_TRUE(savemesh::matchCommand("filter led Off ", "filter led", &arg));
  EXPECT_TRUE(savemesh::parseOnOff(arg, &v));
  EXPECT_EQ(v, 0);
  EXPECT_TRUE(savemesh::matchCommand("filter led maybe", "filter led", &arg));
  EXPECT_FALSE(savemesh::parseOnOff(arg, &v));
  EXPECT_TRUE(savemesh::parseOnOff("off", &v));
  EXPECT_EQ(v, 0);
  EXPECT_FALSE(savemesh::parseOnOff("maybe", &v));
  EXPECT_FALSE(savemesh::parseOnOff("", &v));
  EXPECT_FALSE(savemesh::matchCommand("filter ledx", "filter led", &arg));
  EXPECT_FALSE(savemesh::matchCommand("filter ledon", "filter led", &arg));
}

TEST(CliParse, LedModeFlags) {
  EXPECT_FALSE(savemesh::ledsEnabledForMode(0));
  EXPECT_TRUE(savemesh::ledsEnabledForMode(1));
  EXPECT_FALSE(savemesh::ledsEnabledForMode(2));  // unknown values are off
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}