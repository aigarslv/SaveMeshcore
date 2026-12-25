#pragma once

namespace savemesh {

// Runs the two "tempradio" timers. A timer is 0 when it is off, and stays pending until the radio
// can be reserved. Restoring comes first: once the temporary period is over, a change that has not
// been applied yet is dropped, so it can never outlive the timer that would undo it.
template<class Radio, class Passed, class Apply, class Restore>
void runTempRadioTimers(unsigned long& apply_at, unsigned long& restore_at, Radio& radio,
                        Passed passed, Apply apply, Restore restore) {
  if (restore_at && passed(restore_at)) {
    apply_at = 0;
    if (!radio.tryBeginMaintenance()) return;
    restore();
    radio.endMaintenancePreservingRx();
    restore_at = 0;
  } else if (apply_at && passed(apply_at) && radio.tryBeginMaintenance()) {
    apply();
    radio.endMaintenancePreservingRx();
    apply_at = 0;
  }
}

}
