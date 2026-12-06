"""Audit actual Reader objects, shared visitors, usage requirements and final link inputs."""
from pathlib import Path
import hashlib
import json
import re
import subprocess
import sys

ninja, build, executable, extension, config = sys.argv[1:]
root = Path(build)
metadata = dict(line.split("=", 1) for line in
                (root / f"reader-targets-{config}.txt").read_text(encoding="utf-8").splitlines())
repo = Path(metadata["source"])
audit = root / "reader-audit"
audit.mkdir(exist_ok=True)


def run(command):
    result = subprocess.run(command, capture_output=True, check=True)
    return result.stdout.decode(errors="replace").replace("\\", "/")


def ninja_report(tool, *targets):
    return run([ninja, "-C", build, "-t", tool, *targets])


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        sys.exit(message)


sources = [repo / "engine/gameplay_packed" / name
           for name in metadata["reader_sources"].split("|") if name.endswith(".cpp")]
require(sources, "Reader target has no source objects")
objects = ["cuexis/engine/gameplay_packed/CMakeFiles/cuexis_gameplay_packed_read.dir/"
           + path.relative_to(repo / "engine/gameplay_packed").as_posix() + extension
           for path in sources]
consumer_object = f"CMakeFiles/rr_gameplay_compiled_reader.dir/main.cpp{extension}"
consumer_headers = ninja_report("deps", consumer_object)
reader_headers = ninja_report("deps", *objects)
commands = ninja_report("commands", executable).splitlines()
link = next(command for command in reversed(commands)
            if executable in command and "cuexis_gameplay_packed_read" in command)
(root / "reader-closure.txt").write_text(consumer_headers + "\n" + reader_headers
                                        + "\n" + link + "\n", encoding="utf-8")

for expected in ("compiled_capsule.hpp", "prepared_gameplay.hpp", "measured_parameter.hpp"):
    require(expected in consumer_headers, f"Missing expected header {expected}")
consumer_forbidden = ("/source_include/", "/tools_include/", "/legacy_include/",
                      "/judgement/include/", "/judgement_compile/", "/playback/",
                      "/gameplay_capsule.hpp")
for forbidden in consumer_forbidden:
    require(forbidden not in (consumer_headers + metadata["consumer_includes"]).lower(),
            f"Consumer used forbidden header root {forbidden}")
# Private legacy value declarations support the shared row visitors. Their headers do not
# grant the Reader a source target, an author implementation or a public include root.
for forbidden in ("/source_include/", "/tools_include/", "/legacy_include/",
                  "/judgement_compile/", "/playback/", "/gameplay_capsule.hpp"):
    require(forbidden not in (reader_headers + metadata["reader_includes"]).lower(),
            f"Reader implementation used forbidden header root {forbidden}")
allowed_direct = {"cuexis::core", "cuexis::judgement", "cuexis::timing", "cuexis::chart",
                  "cuexis::chart_codec", "cuexis::json_support"}
require(set(metadata["reader_links"].split("|")) == allowed_direct,
        "Reader direct dependencies differ from the contract")
archives = sorted(set(re.findall(r"\bcuexis_[\w+-]+\.(?:lib|a)\b", link)))
allowed_archives = {"cuexis_gameplay_packed_read", "cuexis_judgement", "cuexis_chart_codec",
                    "cuexis_chart", "cuexis_timing", "cuexis_json_support", "cuexis_core",
                    "cuexis_core-candidate"}
require(archives, "Final linker command contains no Cuexis archives")
for archive in archives:
    require(Path(archive).stem in allowed_archives, f"Forbidden linked archive {archive}")
map_path = root / "reader.map"
require(map_path.stat().st_size, "Empty link map")

headers = {Path(line.strip()) for line in (consumer_headers + reader_headers).splitlines()
           if line.startswith("    ") and Path(line.strip()).is_file()}
source_inputs = set(sources) | {path for path in headers if path.is_relative_to(repo)}
source_inputs.update(path for path in Path(__file__).parent.iterdir() if path.is_file())
source_inputs.update(repo / path for path in (
    "CMakeLists.txt", "engine/gameplay_packed/CMakeLists.txt", "engine/judgement/CMakeLists.txt",
    "engine/chart/CMakeLists.txt", "tests/playback/fixtures/settlement_buffer/source.capsule"))
source_before = {str(path): digest(path) for path in sorted(source_inputs)}

# Undefined references catch forced pointers as well as direct calls. Shared visitors are also
# reviewed below, since template code can live in private headers and .inc files.
forbidden_symbols = re.compile(
    r"\b(?:assembleGameplay|prepareResolvedGameplay|semanticDiff|compilePattern|resolveGrace|"
    r"resolveRequirementGrace|ChartV4Resolver|ChartCompiler|AnimationCompiler|"
    r"compilePreparedArtifact|encodeCompiledCapsule|encodeCompiledGraph)\b|"
    r"\?(?:decode|decodeGraph|encode|encodeGraph)@gameplay_packed@cuexis@@")
compiler = Path(metadata["compiler"])
symbol_tool = compiler.with_name("dumpbin.exe") if compiler.name.lower() == "cl.exe" else None
symbol_reports = {}
for obj in objects:
    if symbol_tool is not None:
        symbols = run([str(symbol_tool), "/symbols", str(root / obj)])
        external = [line for line in symbols.splitlines() if "UNDEF" in line]
    else:
        require(metadata["nm"], "No symbol inspector configured")
        symbols = run([metadata["nm"], "-u", "-C", str(root / obj)])
        external = symbols.splitlines()
    (audit / (Path(obj).name + ".symbols.txt")).write_text(symbols, encoding="utf-8")
    matches = [line for line in external if forbidden_symbols.search(line)]
    require(not matches, f"Reader object {obj} references a forbidden operation: {matches}")
    symbol_reports[obj] = {"sha256": digest(root / obj), "forbidden_references": matches}

# This named source audit covers compiled Reader/visitor code. Base Chart/Judgement declarations
# and their separately compiled compatibility implementations remain recorded in the manifest.
non_code = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
audited_sources = sorted(path for path in source_inputs
                         if path.is_relative_to(repo / "engine/gameplay_packed")
                         and path.suffix in (".cpp", ".hpp", ".inc"))
for path in audited_sources:
    code = non_code.sub(lambda match: "\n" * match.group().count("\n"),
                        path.read_text(encoding="utf-8-sig"))
    match = forbidden_symbols.search(code)
    require(match is None, f"Reader source/visitor invokes a forbidden operation: {path}: "
            + (match.group() if match else ""))

map_text = map_path.read_text(errors="replace")
retained = sorted(set(re.findall(r"(?:assembleGameplay|prepareResolvedGameplay|semanticDiff)",
                                 map_text)))
source_after = {str(path): digest(path) for path in sorted(source_inputs)}
require(source_before == source_after, "Source changed during Reader closure audit")
receipt = {
    "status": "passed",
    "scope": "standalone build-tree static Reader; retained base symbols audited separately",
    "metadata": metadata,
    "allowed_direct_dependencies": sorted(allowed_direct),
    "linked_cuexis_archives": archives,
    "consumer_object_sha256": digest(root / consumer_object),
    "reader_objects": symbol_reports,
    "audited_sources": [str(path) for path in audited_sources],
    "private_legacy_value_headers": sorted(str(path) for path in headers
                                           if "/judgement/include/" in path.as_posix()),
    "retained_base_symbols_in_map": retained,
    "named_old_operation_review": {
        "operations": ["ChartV4Resolver", "ChartCompiler", "AnimationCompiler", "compilePattern",
                       "resolveGrace", "resolveRequirementGrace", "assembleGameplay",
                       "prepareResolvedGameplay", "semanticDiff"],
        "reader_object_forbidden_matches": 0,
        "reader_source_forbidden_matches": 0,
        "retained_base_symbols_in_map": retained,
        "scope": "Reader objects and compiled Reader/visitor sources; base Chart/Judgement "
                 "compatibility symbols remain linkable and are audited separately in the map",
    },
    "source_sha256": source_after,
    "binary_sha256": {str(path): digest(path) for path in (
        root / executable, map_path, Path(metadata["reader_archive"]),
        Path(metadata["judgement_archive"]))},
}
(audit / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
print(f"Reader closure passed: {len(objects)} objects, {len(audited_sources)} sources/visitors; "
      f"retained map symbols={retained}")
