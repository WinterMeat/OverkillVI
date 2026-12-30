"""Compile and exercise the actual body-management code against a fake game boundary."""
import os
import shutil
from pathlib import Path
import subprocess
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parents[1]
out = Path(os.environ.get("OVERKILL_TEST_OUT", root / "obj" / "body-tests")).resolve()
out.mkdir(parents=True, exist_ok=True)
core = Path(os.environ.get("OVERKILL_CORE", root / "overkill_core.hpp"))
source = core.read_text(encoding="utf-8-sig")
(out / "animal_types_under_test.hpp").write_text(source[source.index("enum WType {"):source.index("// The game's weapon group hashes")])
(out / "animal_scan_under_test.hpp").write_text(
    source[source.index("struct Hold {" if "struct Hold {" in source else "struct Grip {"):source.index("bool is_persistent(")]
    + source[source.index("struct Source {"):source.index('#include "vehicle_impacts.hpp"')]
    + source[source.index("// Whether a damager is you") if "// Whether a damager is you" in source else source.index("void scan()"):source.index("// ------------------------------------------------------------------ bodies")])
(out / "gore_abi_under_test.hpp").write_text((root / "include/overkill_gore_api.h").read_text())
(out / "gore_aftermath_under_test.hpp").write_text(
    source[source.index("struct Fall {"):source.index("Rng g_rng{")]
    + source[source.index("constexpr uint64_t kHeadMask"):source.index("// ------------------------------------------------------------------ weapon tuning")]
    + source[source.index("int64_t bite_here("):source.index("const OverkillGoreV1 g_gore_table")]
    + source[source.index("const OverkillGoreV1 g_gore_table"):source.index(";", source.index("const OverkillGoreV1 g_gore_table"))+1])
protection_start = source.index("bool is_persistent(") if "bool is_persistent(" in source else source.index("bool is_story(")
protection = source[protection_start:source.index("// What hurt a ped:")]
bodies = source[source.index("namespace bodies {"):source.index("} // namespace bodies") + len("} // namespace bodies")]
(out / "body_management_under_test.hpp").write_text(protection + "\n" + bodies)
(out / "ini_path_under_test.hpp").write_text(source[source.index("inline void ini_beside("):source.index("// image_base 0:")])
(out / "slowmo_under_test.hpp").write_text(source[source.index("void end()"):source.index("} // namespace slowmo")])
(out / "impact_effective_under_test.hpp").write_text(
    source[source.index("inline bool impact_type("):source.index("// What a type or weapon falls back on")])
(out / "impact_menu_under_test.hpp").write_text(
    source[source.index("enum Row {"):source.index("// kill cam rows come")]
    + source[source.index("struct Page { const char* id;"):source.index("void remove_pages(")]
    + source[source.index("int sel_type = TPistol;"):source.index("bool type_has_weapons(")])
menu = source[source.index("namespace menu {"):source.index("} // namespace menu")]
(out / "menu_api_under_test.hpp").write_text(source[source.index("struct MenuApi {"):source.index("namespace guide { bool available()")])
(out / "menu_rows_under_test.hpp").write_text(
    menu[menu.index("// kill cam rows come"):menu.index("const MenuApi* api = nullptr;")]
    + menu[menu.index("bool fatal_note("):menu.index('#include "menu_values.hpp"')]
    + '#include "menu_values.hpp"\n'
    + menu[menu.index("std::array<float, Count> sent{}"):menu.index("double retry = 0;")]
    + menu[menu.index("bool* flag(int row)\n{"):menu.index("void VISE_CALL on_real(")]
    + "void VISE_CALL on_real(void*, float) {}\nvoid VISE_CALL on_toggle(void*, int32_t) {}\nvoid VISE_CALL on_action(void*) {}\n")
(out / "menu_build_under_test.hpp").write_text(menu[menu.index("void build()\n{"):menu.index("void tick()\n{")])
(out / "tunings_under_test.hpp").write_text(source[source.index("enum TuneMode {"):source.index("// The weapon's type as the game groups it")])
(out / "tuning_use_under_test.hpp").write_text(source[source.index("inline bool impact_type("):source.index("// Whether a cut limb falls or flies is up to")])
(out / "tuning_file_under_test.hpp").write_text(source[source.index("std::string tune_text("):source.index("// ------------------------------------------------------------------ detection")]
    + source[source.index("bool read_bool(const char* key"):source.index("\n}\n", source.index("bool read_bool(const char* key")) + 3]
    + source[source.index("void read_tuning()"):source.index("void read_config()")]
    + "template <class W> void write_tuning(W w)\n{\n" + source[source.index('    w("Tuning", kModeKeys'):source.index("void save_config()")])
(out / "wound_parts_under_test.hpp").write_text(source[source.index("struct BonePart {"):source.index("// Reference bones for hits")])
(out / "limb_group_under_test.hpp").write_text(source[source.index("int limb_group(int limb)"):source.index("bool limb_gone(")])
# which way a limb goes and how hard follows the attack: no odds, no setting
assert "cause_drop" not in source and "t.drop" not in source and source.count("cause_throw(") == 3
(out / "tune_text_under_test.hpp").write_text(source[source.index("std::string tune_text("):source.index("std::string type_key(")])
(out / "setup_steps_under_test.hpp").write_text(
    source[source.index("struct Step { const char* title;"):source.index("\nbool is_open = false;", source.index("struct Step { const char* title;"))])
vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
vs = subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-requires",
                              "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
(out / "holds_under_test.hpp").write_text(source[source.index("constexpr float kBiteNear"):source.index("// Animals leave someone alone who is down and alive")])
(out / "find_game_under_test.hpp").write_text(source[source.index("bool safe_copy("):source.index("// ------------------------------------------------------------------ game ABI")]
    + "namespace game {\n" + source[source.index("constexpr uintptr_t ctor_rva"):source.index("constexpr uintptr_t entity_to_handle_rva")]
    + source[source.index("constexpr uint8_t ctor_sig[]"):source.index("struct alignas(16) Request {")] + "bool available = false;\n"
    + source[source.index("template <size_t N>\nbool matches("):source.index("struct Pool {")] + "}\n")
test_names = ["body_management", "impact_rules", "vehicle_impacts", "ini_path", "slowmo", "impact_menu", "gore_aftermath", "animal_scan", "gore_life", "player_gore", "black_window", "cut_push", "wounds", "mortal_hits", "places", "menu_values", "tunings", "holds", "find_game"]
# the compiler's environment once, then every test compiled and run on its own, a few at a time
setup = out / "compiler-env.cmd"
setup.write_text('@echo off\ncall "' + vs + '\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul 2>nul\nset\n')
listing = subprocess.check_output(["cmd.exe", "/d", "/c", str(setup)], text=True, errors="replace")
env = dict(line.split("=", 1) for line in listing.splitlines() if "=" in line[1:])
path = next(v for k, v in env.items() if k.upper() == "PATH")
cl = shutil.which("cl.exe", path=path)
flags = os.environ.get("OVERKILL_TEST_FLAGS", "").split()


def run(name):
    """(ok, output) of compiling and running one test"""
    if name == "gore_api_c": # compiled as C only: the header must work there
        args = [cl, "/nologo", "/TC", "/c", "/W4", "/I", str(root), str(root / "tests/gore_api_c.c"), "/Fo:" + str(out / "gore_api_c.obj")]
    else:
        args = [cl, "/nologo", "/std:c++20", "/EHsc", "/W4", *flags, "/I", str(out), "/I", str(root), str(root / f"tests/{name}.cpp"),
                "/Fo:" + str(out / f"{name}.obj"), "/Fe:" + str(out / f"{name}.exe")]
    built = subprocess.run(args, cwd=out, env=env, text=True, errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if built.returncode or name == "gore_api_c":
        return built.returncode == 0, built.stdout
    blood = os.environ.get("OVERKILL_CORE_BLOOD")
    test = subprocess.run([str(out / f"{name}.exe"), *([blood] if name == "gore_life" and blood else [])], cwd=out, text=True,
                          errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return test.returncode == 0, built.stdout + test.stdout


status = 0
with ThreadPoolExecutor(4) as pool:
    for ok, text in pool.map(run, [*test_names, "gore_api_c"]):
        print(text, end="", flush=True)
        status |= not ok
# Old INI/preset values must not be capable of re-enabling player/companion/story gore.
assert 'read_bool("SpareCompanions"' not in source
assert 'read_bool("SpareStoryCharacters"' not in source
# Throwing people out of cars is left to the game: old keys must stay ignored.
assert "Ejection" not in source
if not os.environ.get("OVERKILL_TEST_FLAGS"):
    # Survivors are topped up after the scan has seen the hits on them, and SetupDone is never read from a preset.
    run = source[source.index("inline void tick(double dt)"):]
    assert run.index("    scan();") < run.index("    bleed_tick();")
    # Wounds read who did the damage before the scan forgets it.
    assert run.index("    wounds::tick();") < run.index("    scan();")
    # The dismemberment switch stops cuts only: in the main loop it picks the game's own switches and nothing else.
    loop = run[:run.index("\ninline ")]
    assert loop.count("g_cfg.enabled") == 2 and "if (cuts) native_gore::enable(" in loop and "else native_gore::block();" in loop
    assert loop.index("player_gore::tick(") < loop.index("    bodies::tick();")
    # every place that takes something off asks for it
    scan = source[source.index("void scan()"):source.index("// ------------------------------------------------------------------ bodies")]
    assert "const bool can_cut = g_cfg.enabled && tune.cut;" in scan and scan.count("tune.cut") == 1
    # its old name is still read, and every row says something
    assert 'read_bool("Dismemberment", read_bool("Enabled", true))' in source
    texts = source[source.index("const char* describe(int row)"):]
    texts = texts[:texts.index("\nvoid build()")]
    enum = source[source.index("enum Row {"):source.index("// kill cam rows come")]
    enum = "\n".join(line.split("//")[0] for line in enum[enum.index("{") + 1:].splitlines())
    rows = [r.split("=")[0].strip() for r in enum[:enum.index("Count")].split(",")]
    silent = {"HeadInjury", "HeadExit", "HeadGore", "ImpactPartFirst", "TPartFirst", "CamFirst", "CamLast", "PresetFirst", "PresetLast", ""}
    assert "row = same_row(row);" in texts # Jason and Lucia's rows say what the ones they copy say
    silent |= set(rows[rows.index("YRealism"):rows.index("YFallMin") + 1])
    missing = [r for r in rows if r not in silent and not __import__("re").search(rf"case {r}:", texts)]
    assert not missing, missing
    assert 'read_bool("SetupDone"' not in source
raise SystemExit(status)
