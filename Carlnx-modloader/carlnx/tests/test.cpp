// The index and the merging, on a small modloader/ folder in build/
#include "index.h"
#include "merge.h"
#include "text.h"

#include <sys/stat.h>

static int failed;
#define CHECK(what) do { if (!(what)) failed++, printf("line %d: %s\n", __LINE__, #what); } while (0)

static void put(const std::string &path, const std::string &text)
{
    for (size_t at = 0; (at = path.find('/', at + 1)) != std::string::npos;)
        mkdir(path.substr(0, at).c_str(), 0777);
    CHECK(write_file(path, text));
}

static int count(const std::string &text, const std::string &part)
{
    int times = 0;
    for (size_t at = 0; (at = text.find(part, at)) != std::string::npos; at += part.size())
        times++;
    return times;
}

static std::string winner(const Index &index, const char *path)
{
    std::vector<const File *> files = index.find(path);
    return files.empty() ? "" : index.mods[files[0]->mod].name;
}

static void test_index()
{
    const std::string root = "build/mods";
    CHECK(!system("rm -rf build/mods"));
    put(root + "/modloader.ini", "[Folder.Config]\nProfile = Mine ; a note\n[Profiles.Mine.Config]\nParents=Base\n"
        "[Profiles.Mine.Priority]\nLow=10\nOff=0\n[Profiles.Base.IgnoreMods]\nbad*\n[Profiles.Base.IgnoreFiles]\n"
        "*.bak\nA/skip\\*.dff\nskip/*.dff\n[Profiles.Other.ExclusiveMods]\nTheirs\n");
    put(root + "/A/Infernus.dff", "aaa");
    put(root + "/A/skip/no.dff", "aaa");
    put(root + "/A/old.bak", "aaa");
    put(root + "/A/some folder/Data/maps/x.ide", "a");
    put(root + "/A/handling.cfg", "a");
    put(root + "/A/hud.txd", "a");
    put(root + "/A/txd/ld_beat.txd", "a");
    put(root + "/A/map.ipl", "bnry");
    put(root + "/A/text.ipl", "inst");
    put(root + "/A/gta3.img/nodes1.dat", std::string(3000, 'n'));
    put(root + "/A/loose.asi", "a");
    put(root + "/A/much_too_long_a_name_for_it.dff", "a");
    put(root + "/b/infernus.DFF", "bbb");
    put(root + "/b/data/handling.cfg", "b");
    put(root + "/Low/infernus.dff", "low");
    put(root + "/Low/hud.txd", "low");
    put(root + "/Off/infernus.dff", "off");
    put(root + "/bad one/infernus.dff", "bad");
    put(root + "/Theirs/infernus.dff", "x");
    put(root + "/_ignore/infernus.dff", "x");
    std::string image("VER2\2\0\0\0", 8);
    image += std::string("\1\0\0\0\2\0\0\0", 8) + "Car.dff" + std::string(17, '\0');
    image += std::string("\3\0\0\0\2\0\0\0", 8) + "infernus.dff" + std::string(12, '\0');
    put(root + "/b/models/new.img", image);
    put(root + "/b/bad.img", "VER2");

    Index index;
    index.scan(root);
    CHECK(index.mods.size() == 3 && index.mods[0].name == "b" && index.mods[2].name == "Low");
    CHECK(winner(index, "data/handling.cfg") == "b" && index.find("data/handling.cfg").size() == 2);
    CHECK(winner(index, "models/hud.txd") == "A");
    CHECK(winner(index, "models/txd/ld_beat.txd") == "A" && winner(index, "data/ld_beat.txd") == "A");
    CHECK(winner(index, "data/maps/x.ide") == "A" && winner(index, "data/maps/la/x.ide") == "");
    CHECK(winner(index, "data/old.bak") == "" && winner(index, "text.ipl") == "A");
    std::map<std::string, Streamed> streamed;
    for (const Streamed &item : index.streamed)
        CHECK(streamed.insert(std::make_pair(item.name, item)).second);
    CHECK(streamed.size() == 4);  // infernus, map, nodes1, car
    CHECK(streamed["infernus.dff"].path == root + "/b/infernus.DFF" && streamed["infernus.dff"].size == 1);
    CHECK(streamed["nodes1.dat"].size == 2 && streamed["map.ipl"].size == 1);
    CHECK(streamed["car.dff"].offset == 1 && streamed["car.dff"].size == 2);
    CHECK(index.skipped.size() == 3);  // the .asi, the long name, bad.img
}

static void test_merge()
{
    const std::string handling = "; a note\r\nCAR 1.0 2.0 F\r\nVAN 3.0 4.0 R\r\n% BOAT 1\r\n^ 0 1\r\n;the end\r\n";
    std::string got = merge("data/handling.cfg", handling, {
        {"CAR 1 2.00 F\nVAN 9 4 R\n", true},                 // the car isn't changed, only written otherwise
        {"CAR 5 2 F\nVAN 8 4 R\n% BOAT 7\nNEW 1 1 F\n", true},
        {"Hello, see the CAR\nVAN 7 4 R\nCAR 6 2 F\nCAR 6 2\n", false}});
    CHECK(got == "; a note\r\nCAR 5 2 F\r\nVAN 9 4 R\r\nNEW 1 1 F\r\n% BOAT 7\r\n^ 0 1\r\n;the end\r\n");
    CHECK(merge("data/handling.cfg", handling, {}) == handling);
    got = merge("data/handling.cfg", handling, {{"To install:\nput this in handling.cfg\nVAN 7 4 R\n", false}});
    CHECK(count(got, "VAN 7 4 R") == 1 && count(got, "VAN") == 1 && count(got, "install") == 0);

    const std::string cars = "col\r\n0,0,0 # black\r\n1,1,1 # white\r\nend\r\ncar\r\nvan, 1,2, 3,4\r\nbus, 1,1\r\nend\r\n"
                             "car4\r\ncamper, 1,1,1,1\r\nend\r\n";
    got = merge("data/carcols.dat", cars, {{"col\n0,0,0\n9,9,9\n5,5,5\nend\ncar4\nvan, 1,2,3,4\nend\n", true},
                                           {"bus, 5,5\ncamper, 2,2\n", false}});
    CHECK(got == "col\r\n0,0,0 # black\r\n9,9,9\r\n5,5,5\r\nend\r\ncar\r\nbus, 5,5\r\nend\r\n"
                 "car4\r\ncamper, 1,1,1,1\r\nvan, 1,2,3,4\r\nend\r\n");

    const std::string mods = "link\r\na_l, a_r\r\nend\r\nmods\r\nvan, x_1\r\nend\r\nwheel\r\n0, w_1\r\nend\r\n";
    got = merge("data/carmods.dat", mods, {{"mods\nvan, x_1, x_2\nbus, x_3\nend\n", true}});
    CHECK(got == "link\r\na_l, a_r\r\nend\r\nmods\r\nvan, x_1, x_2\r\nbus, x_3\r\nend\r\nwheel\r\n0, w_1\r\nend\r\n");

    // a skill's line is the third of its name
    const std::string weapons = "$ GUN 1\r\n$ GUN 2\r\n$ GUN 3\r\n% gun 0.1\r\n\r\nENDWEAPONDATA\r\n";
    got = merge("data/weapon.dat", weapons, {{"$ GUN 1\n$ GUN 2\n$ GUN 30\nENDWEAPONDATA\n", true}});
    CHECK(got == "$ GUN 1\r\n$ GUN 2\r\n$ GUN 30\r\n% gun 0.1\r\n\r\nENDWEAPONDATA\r\n");

    const std::string level = "IMG A.IMG\r\n\r\nIDE DATA\\A.IDE\r\nIDE DATA\\B.IDE\r\n\r\nIPL DATA\\A.IPL\r\n";
    got = merge("data/gta.dat", level, {{"IMG A.IMG\nIDE DATA/A.IDE\nIDE DATA\\C.IDE\nIPL DATA\\A.IPL\n", true},
                                        {"IPL files\nIPL DATA\\D.IPL\nI am a line\n", false}});
    CHECK(got == "IMG A.IMG\r\n\r\nIDE DATA\\A.IDE\r\nIDE DATA\\C.IDE\r\n\r\nIPL DATA\\A.IPL\r\nIPL DATA\\D.IPL\r\n");

    const std::string ide = "cars\r\n400, a, car\r\nend\r\n";
    got = merge("data/vehicles.ide", ide, {{"cars\n400, b, car\n612, n, car\nend\n", true}, {"400, a, car\n400, z, car\n", false}});
    CHECK(got == "cars\r\n400, b, car\r\n612, n, car\r\nend\r\n");
}

int main()
{
    CHECK(wildcard("*.dff", "a/B.DFF") && wildcard("a?c*", "abc") && !wildcard("a*c", "ab") && wildcard("*", ""));
    test_index();
    test_merge();
    puts(failed ? "FAILED" : "all passed");
    return failed != 0;
}
