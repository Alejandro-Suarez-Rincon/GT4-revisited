// Words that a race movie of the disc has as pictures, and misspells.
#pragma once

#include "formats/tex1.h"
#include "gt4r/race/strobe.h"

#include <optional>

namespace gt4r::race {

// The Spanish license results page (menu/ES/result_license.strb) writes its RETRY "REINTENTER"; the license pause's own
// picture has "Reintentar". The picture of its EXIT, "SALIR", in the same lettering and height, has the A.
struct MisspeltRetry {
    size_t retry = 0, exit = 0; // the two words' pictures
};
std::optional<MisspeltRetry> misspelt_retry(const StrobeMovie& movie);
// `retry` with its last E made SALIR's A. Pictures of other sizes stay as they are (false).
bool mend_retry(gt3r::Tex1::Image& retry, const gt3r::Tex1::Image& exit);

} // namespace gt4r::race
