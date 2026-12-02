#include "RecordDirectory.h"
#include "Platform.h"

std::filesystem::path recordDirectory() {
    const auto directory=platform::applicationDirectory();
    return directory.empty() ? directory : directory/"records";
}
