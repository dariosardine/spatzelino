#pragma once
#include <functional>
#include <string>
// quelle fills interleaved stereo frames and says how many, 0 = end. ziel gets the decoded frames. datei = place for a temporary .m4a.
bool aacProbe (const std::wstring& datei, int rate, int kbit, const std::function<int (float*, int)>& quelle, const std::function<bool (const float*, int)>& ziel);
