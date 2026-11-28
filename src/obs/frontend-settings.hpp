#pragma once

// OBS adapter: OBS's own settings the plugin follows (Settings → General: the confirmations before starting and
// stopping a stream or a recording). Free of obs.h.

namespace fiji::obs {

bool warnBeforeStartingStream();
bool warnBeforeStoppingStream();
bool warnBeforeStoppingRecord();

} // namespace fiji::obs
