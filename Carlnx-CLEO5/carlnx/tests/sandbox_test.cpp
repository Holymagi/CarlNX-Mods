// What scripts may write, move and delete (src/sandbox.h)
#include "sandbox.h"
#undef NDEBUG
#include <assert.h>

static const std::string ROOT = "sdmc:/switch/CarlNX";

// As a script's path arrives: joined to the game's folder, then made plain (engine.cpp, resolve)
static bool blocked(const std::string &path, const std::string &replacements = "update")
{
    return is_protected(normal_path(ROOT + "/" + path), ROOT, replacements);
}

static void outside()
{
    assert(inside_folder(ROOT, ROOT) && inside_folder(ROOT + "/cleo/a.ini", ROOT));
    assert(inside_folder("SDMC:/Switch/carlnx/a.ini", ROOT));
    assert(!inside_folder("sdmc:/switch/CarlNX-ASI/CarlNX-ASI.nro", ROOT));
    assert(!inside_folder("sdmc:/switch", ROOT) && !inside_folder("", ROOT));
    assert(blocked("../CarlNX-ASI/a.txt") && blocked("../../atmosphere/a.txt") && blocked("cleo/../../a.txt"));
    assert(blocked("..\\..\\atmosphere\\a.txt") && blocked("../../../../a.txt"));
    assert(is_protected("sdmc:/a.txt", ROOT, "update") && is_protected("ums0:/a.txt", ROOT, "update"));
    assert(is_protected(ROOT + "/../a.txt", ROOT, "update"));  // even if it came here as it is
}

static void programs()
{
    assert(blocked("mod.asi") && blocked("MOD.ASI") && blocked("cleo/mod.asi") && blocked("scripts/mod.asi") && blocked(".asi"));
    assert(blocked("mod.asi.") && blocked("mod.asi ") && blocked("mod.asi. .") && blocked("cleo\\mod.AsI"));
    assert(blocked("gta_sa.nro") && blocked("cleo/other.nro") && blocked("gta_sa.elf"));
    assert(blocked("gta_sa.elf.symbols.txt") && blocked("gta_sa.symbols.txt") && blocked("GTA_SA~1.NRO") && blocked("GTA_SA~1.TXT"));
    assert(!blocked("mod.asi.txt") && !blocked("cleo/asi") && !blocked("cleo/symbols.txt"));
}

static void folders()
{
    for (const char *folder : {"scripts", "plugins", "update", "modloader", "anim", "audio", "data", "models", "movies", "text", "cleo/cleo_saves"}) {
        std::string name = folder;
        assert(blocked(name) && blocked(upper(name)) && blocked(name + "/a.txt") && blocked(name + "/b/a.txt"));
        assert(blocked(name + ".") && blocked(name + " /a.txt") && blocked("cleo/../" + name + "/a.txt"));
        assert(!blocked(name + "2/a.txt"));
    }
    assert(blocked("data\\maps\\a.ipl") && blocked("cleo\\CLEO_SAVES\\cs0.sav"));
    assert(!blocked("cleo/data/a.txt") && !blocked("cleo/text/a.txt"));
}

static void files()
{
    assert(blocked("global.ini") && blocked("Global.INI") && blocked("carlnx_install.log") && blocked("user/carlnx_install.log"));
    assert(blocked("user/alsoft.ini") && blocked("USER/AlSoft.ini") && blocked("user/settings.ini") && blocked("user/gta_sa.set"));
    assert(blocked("user/GTASAsf1.b") && blocked("user/gtasasf8.B") && blocked("user\\GTASAsf3.b."));
}

static void replacements()
{
    assert(replacements_folder("") == "update" && replacements_folder("[GlobalSets]\r\nLoadPlugins=1\r\n") == "update");
    assert(replacements_folder("[FileLoader]\r\nOverloadFromFolder = mods ; mine\r\n") == "mods");
    assert(replacements_folder("overloadfromfolder=a\nOverloadFromFolder=b/c\n") == "b/c");
    assert(replacements_folder(";OverloadFromFolder=mods\n") == "update" && replacements_folder("OverloadFromFolder=\n") == "");
    assert(blocked("mods/models/a.txt", "mods") && blocked("B/C/a.txt", "b\\c\\") && blocked("update/a.txt", "mods"));
    assert(!blocked("mods/a.txt") && !blocked("b/a.txt", "b/c") && !blocked("cleo/a.ini", "") && !blocked("cleo/a.ini", "."));
}

// What scripts do write
static void allowed()
{
    for (const char *path : {"", "cleo", "cleo/a.ini", "cleo/keys.ini", "cleo/cleo_text/a.fxt", "cleo/a b/c.d.txt", "a.ini", "a~b.txt",
                             "user", "user/a.txt", "user/Gallery/a.jpg", "user/GTASAsf1.txt", "CLEO\\A.INI"})
        assert(!blocked(path));
}

int main()
{
    outside();
    programs();
    folders();
    files();
    replacements();
    allowed();
    puts("sandbox: all good");
}
