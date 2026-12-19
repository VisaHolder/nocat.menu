// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Settings > Skip Title Screens: gets you from the title into your save by itself. VODKA can play timed button presses
// (LARP_INPUT_SCRIPT) and reads that name a few seconds after mods load, so it's set here, for this run of the game only.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "core.h"
namespace nocat {
void skipTitle() {  // from DllMain: plain Windows calls only
    const std::wstring dir = util::dataDir(), ini = dir + L"settings.ini", file = dir + L"skip-title.txt";
    if (GetEnvironmentVariableW(L"LARP_INPUT_SCRIPT", nullptr, 0) != 0) return;  // somebody's own script
    bool on = false;
    if (FILE* f = _wfopen(ini.c_str(), L"rb")) {
        char line[512];
        while (fgets(line, sizeof line, f)) if (strncmp(line, "skip_title=", 11) == 0) on = atoi(line + 11) != 0;
        fclose(f);
    }
    if (!on) return;
    if (FILE* f = _wfopen(file.c_str(), L"wb")) {
        fputs("# nocat: presses the select button through the title and menu, then stops\n", f);
        for (int s = 10; s <= 52; s += 3) fprintf(f, "%ds press A 150\n", s);
        fclose(f);
        SetEnvironmentVariableW(L"LARP_INPUT_SCRIPT", file.c_str());
    }
}
}  // namespace nocat
