"""Run the three compile/package executables passed by CMake, using owned scratch files."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile


FIXTURES = Path(__file__).resolve().parents[1] / 'fixtures'
AUTHOR = FIXTURES / 'gameplay_author'
CHART = FIXTURES / 'chart_format_update'


def run(tool, args, cwd, expected):
    proc = subprocess.run([tool, *args], cwd=cwd, capture_output=True, timeout=45)
    print(tool.name, *args, 'exit', proc.returncode, flush=True)
    if proc.returncode != expected:
        raise RuntimeError((proc.stdout, proc.stderr))
    return proc.stdout, proc.stderr


def contents(path):
    return {p.relative_to(path): p.read_bytes() if p.is_file() else None
            for p in path.rglob('*')}


def candidate_source_base(path, second_source=False, execution_profile=None, normalization=None):
    root = CHART / 'cfu_f_reference_project'
    twin = FIXTURES.parent / 'gameplay_packed/fixtures'
    source_path = 'assets/charts/main.cuexis.chart.json'
    source = (twin / 'presentation_source_twin.chart.json').read_bytes()
    module = (twin / 'core_twin_module.cxt.json').read_bytes()
    if execution_profile is not None or normalization is not None:
        chart, core = json.loads(source), json.loads(module)
        for common in (chart['gameplay']['common'], core['extensions']['cuexis.gameplay.v3']['common']):
            if execution_profile is not None:
                common['executionProfile'] = execution_profile
            if normalization is not None:
                common['normalizationProfileToken'] = normalization
        source = json.dumps(chart, separators=(',', ':')).encode()
        module = json.dumps(core, separators=(',', ':')).encode()
    project = json.loads((root / 'cuexis.project.json').read_bytes())
    index = root / 'assets/cuexis.asset-index.json'
    entries = {'assets/cuexis.asset-index.json': index.read_bytes(),
               'templates/core.cxt': module,
               'templates/move-y.cxt': (twin / 'presentation_twin.cxt.json').read_bytes()}
    for asset in json.loads(index.read_bytes())['assets']:
        name = 'assets/' + asset['source']
        entries[name] = (root / name).read_bytes()
    rows = [{
        'format': 'cuexis.gameplay-entry', 'version': 2, 'path': source_path,
        'playback': True, 'entryKind': 'chart', 'encoding': 'source-json',
        'compilerProfile': 'gameplay.author.beat-us.v1',
        'artifactIdentity': hashlib.sha256(source).hexdigest()}]
    entries[source_path] = source
    if second_source:
        source_path = 'assets/charts/zz-hard.cuexis.chart.json'
        rows.append({**rows[0], 'path': source_path})
        entries[source_path] = source
    project['extensions']['cuexis.gameplay-entry.v2'] = {'entries': rows}
    entries['cuexis.project.json'] = json.dumps(
        project, sort_keys=True, separators=(',', ':')).encode()
    write_candidate(path, entries)
    return source_path


def write_candidate(path, entries):
    manifest = {
        'format': 'cuexis.cxc', 'version': 1, 'project': 'cuexis.project.json',
        'requiredExtensions': [{'id': 'cuexis.gameplay-entry.v2', 'version': 2}],
        'extensions': {},
        'entries': [{'path': name, 'byteCount': len(data),
                     'sha256': hashlib.sha256(data).hexdigest()}
                    for name, data in sorted(entries.items())],
    }
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_STORED) as archive:
        archive.writestr('cuexis.cxc.json', json.dumps(
            manifest, sort_keys=True, separators=(',', ':')).encode())
        for name, data in sorted(entries.items()):
            archive.writestr(name, data)


def main(assembler, candidate, pack):
    with tempfile.TemporaryDirectory(prefix='compile-pack-', dir=Path.cwd()) as scratch:
        work = Path(scratch)
        for tool, diagnostic in [(assembler, b'playback.gameplay.invalid'),
                                 (candidate, b'candidate.tool.arguments'),
                                 (pack, b'Usage: cuexis_cxc_pack')]:
            case = work / tool.stem
            case.mkdir()
            (case / 'output.cxc').write_bytes(b'preserve\0\xff')
            before = contents(case)
            out, err = run(tool, ['--help'], case, 0)
            assert b'Usage: ' + tool.stem.encode() in out and not err
            assert contents(case) == before
            for argv in (['--help', '--output', 'output.cxc'], ['--unknown', 'x']):
                out, err = run(tool, argv, case, 2)
                assert not out and diagnostic in err and contents(case) == before
            if tool == assembler:
                beat_us_cases = (
                    ['beat-us', '--unknown', 'x'],
                    ['beat-us', '--base', 'missing.cxc', '--entry', 'charts/main.json',
                     '--output', 'out', '--publish', 'cxc', '--encoding', 'capsule.5',
                     '--test-only', 'true', '--configuration', 'legacy.json'],
                    ['beat-us', '--base', 'missing.cxc', '--entry', 'charts/main.json',
                     '--output', 'out', '--publish', 'cxc', '--encoding', 'both',
                     '--test-only', 'true'],
                    ['beat-us', '--base', 'missing.cxc', '--entry', 'charts/main.json',
                     '--output', 'out', '--publish', 'cxc', '--encoding', 'capsule.5',
                     '--test-only', 'true', '--graph-budget', '1,1,1,1,1,1,1'],
                )
                for argv in beat_us_cases:
                    out, err = run(tool, argv, case, 2)
                    assert not out and diagnostic in err and contents(case) == before
        packed = work / 'project.cxc'
        run(pack, ['--input', CHART / 'source_project', '--output', packed], work, 0)
        with zipfile.ZipFile(packed) as archive:
            manifest = json.loads(archive.read('cuexis.cxc.json'))
            for entry in manifest['entries']:
                assert hashlib.sha256(archive.read(entry['path'])).hexdigest() == entry['sha256']
            assert 'cuexis.project.json' in archive.namelist()
        foundation = work / 'foundation.packed'
        foundation.write_bytes(bytes.fromhex((AUTHOR / 'cli_foundation.hex').read_text()))
        base = CHART / 'golden/cxc_v1_v4_static.cxc'
        output = work / 'legacy-chart.cxc'
        out, _ = run(candidate, ['--base', base, '--metadata', foundation, '--template',
                     FIXTURES / 'chart_format_foundation/valid/pattern_stair.cxt', '--binding',
                     'invocation.one', '--module', 'pattern.stair', '--export', 'stair',
                     '--output', output], work, 0)
        with zipfile.ZipFile(output) as archive:
            data = archive.read('compiled/chart.packed')
            assert hashlib.sha256(data).hexdigest() == json.loads(out)['artifactIdentity']
        output = work / 'legacy-gameplay.cxc'
        out, _ = run(assembler, ['--base', base, '--foundation', foundation, '--configuration',
                     AUTHOR / 'cli_configuration.json', '--entry-id', 'chart.entry.one',
                     '--test-only', 'true', '--configuration-budget', '131072,64,8192,16384,8192',
                     '--graph-budget', '131072,64,8192,16384,8192,8192,65536', '--source',
                     AUTHOR / 'inline_prototype.json', '--source-kind', 'inline', '--publish',
                     'cxc', '--output', output], work, 0)
        assert json.loads(out)['counts']['requirements'] == 1
        with zipfile.ZipFile(output) as archive:
            project = json.loads(archive.read('cuexis.project.json'))
            entries = project['extensions']['cuexis.gameplay-entry.v1']['entries']
            assert {e['path'] for e in entries} == {'compiled/gameplay.packed', 'compiled/gameplay.graph.json'}
            for entry in entries:
                assert hashlib.sha256(archive.read(entry['path'])).hexdigest() == entry['artifactIdentity']


        base_v2 = work / 'candidate-source.cxc'
        source_path = candidate_source_base(base_v2, normalization='gameplay.normalization.beat-us.v1')
        selected_output = work / 'selected-output.cxc'
        sentinel = b'preserve-before-writer'
        selected_output.write_bytes(sentinel)
        common = ['--base', base_v2, '--entry', source_path, '--output', selected_output,
                  '--publish', 'cxc', '--test-only', 'true']
        budget = '4194304,128,1048576,1048576,262144,131072,1048576'
        missing = common.copy()
        missing[3] = 'not/in/directory.json'
        out, err = run(assembler, ['beat-us', *missing, '--encoding', 'capsule.5'], work, 2)
        assert not out and b'entry_not_declared' in err and selected_output.read_bytes() == sentinel
        out, err = run(assembler, ['beat-us', *common, '--encoding', 'both', '--graph-budget',
                                    '1,1,1,1,1,1,1'], work, 2)
        assert not out and b'budget' in err and selected_output.read_bytes() == sentinel
        out, _ = run(assembler, ['beat-us', *common, '--encoding', 'both', '--graph-budget', budget], work, 0)
        rows = json.loads(out)['entries']
        expected = {'capsule.5': '11785136f5ef64fbb685d27558694bca15a3af62567f247c414b547756b06283',
                    'graph.2': '5a292fa00f8961f1ac6fe23dc22ef91d48dde7132e430b4b7ac8c7df46d56be9'}
        with zipfile.ZipFile(selected_output) as archive, zipfile.ZipFile(base_v2) as base:
            project = json.loads(archive.read('cuexis.project.json'))
            original = json.loads(base.read('cuexis.project.json'))
            assert project['entry'] == original['entry'] and archive.read(source_path) == base.read(source_path)
            entries = project['extensions']['cuexis.gameplay-entry.v2']['entries']
            assert entries == original['extensions']['cuexis.gameplay-entry.v2']['entries'] + rows
            assert [r['encoding'] for r in rows] == list(expected)
            for row in rows:
                assert row['path'] == source_path + '.' + row['encoding']
                assert hashlib.sha256(archive.read(row['path'])).hexdigest() == row['artifactIdentity'] == expected[row['encoding']]
                assert row['compiledSemanticIdentity'] == '0456acee22a8f403852a893f803bb5bbf16f88553a250358e8b6a7ad6d292ab4'
                assert row['expandedEntityCount'] == 4 and row['expandedRequirementCount'] == 2
                assert row['rulesetBinding']['modeId'] == 'standard'
                assert row['resourcePresentationClosure']['assets'][-1]['id'] == 'texture.checker'
            # Both carriers must describe the same owning records and preserve array order.
            carrier_fields = {'path', 'entryKind', 'encoding', 'artifactIdentity'}
            assert {k: v for k, v in rows[0].items() if k not in carrier_fields} == {
                k: v for k, v in rows[1].items() if k not in carrier_fields}
            for row in rows:
                resources = row['resourcePresentationClosure']
                assert set(resources) == {'gameplayResources', 'chartResources', 'assets', 'bindings'}
                assert resources['chartResources'] == sorted(resources['chartResources'])
                assert [a['id'] for a in resources['assets']] == sorted(a['id'] for a in resources['assets'])
                for asset in resources['assets']:
                    name = 'assets/' + asset['logicalSource']
                    assert len(archive.read(name)) == asset['byteCount']
                    assert hashlib.sha256(archive.read(name)).hexdigest() == asset['sha256']
                    assert asset['dependencies'] == sorted(set(asset['dependencies']))
                assert row['sourceOf']['kind'] == 'not-packaged'
                assert row['sourceOf']['documentIds'] == sorted(set(row['sourceOf']['documentIds']))
            for entry in json.loads(archive.read('cuexis.cxc.json'))['entries']:
                assert hashlib.sha256(archive.read(entry['path'])).hexdigest() == entry['sha256']
        for name, authored_execution, compiled_execution in (
                ('ordinary', None, 'gameplay.execution.beat-us.v1'),
                ('rpa', 'gameplay.execution.t4-k4.rpa.v1', 'gameplay.execution.t4-k4.rpa.v1')):
            source_base = work / (name + '-source.cxc')
            output = work / (name + '-output.cxc')
            entry = candidate_source_base(source_base, execution_profile=authored_execution)
            out, _ = run(assembler, ['beat-us', '--base', source_base, '--entry', entry,
                                     '--output', output, '--publish', 'cxc', '--test-only', 'true',
                                     '--encoding', 'both', '--graph-budget', budget], work, 0)
            emitted = json.loads(out)['entries']
            assert [row['encoding'] for row in emitted] == list(expected)
            assert emitted[0]['compiledSemanticIdentity'] == emitted[1]['compiledSemanticIdentity']
            assert emitted[0]['compiledSemanticIdentity'] != rows[0]['compiledSemanticIdentity']
            with zipfile.ZipFile(output) as archive:
                for row in emitted:
                    assert hashlib.sha256(archive.read(row['path'])).hexdigest() == row['artifactIdentity']
                graph = json.loads(archive.read(entry + '.graph.2'))
                assert graph['GPH0'][4] == 'normalization.one'
                assert graph['GPH0'][-1] == compiled_execution
        # Repackage the real process outputs as independent compiled-only bootstraps.
        for row in rows:
            with zipfile.ZipFile(selected_output) as archive:
                compiled_entries = {name: archive.read(name) for name in archive.namelist()
                                    if name.startswith('assets/') and '/charts/' not in name}
                compiled_entries[row['path']] = archive.read(row['path'])
                project = json.loads(archive.read('cuexis.project.json'))
            project['entry']['chart']['path'] = row['path'].removeprefix('assets/')
            project['extensions']['cuexis.gameplay-entry.v2']['entries'] = [row]
            compiled_entries['cuexis.project.json'] = json.dumps(project).encode()
            compiled_only = work / (row['encoding'] + '.cxc')
            write_candidate(compiled_only, compiled_entries)
            call = common.copy()
            call[1], call[3], call[5] = compiled_only, row['path'], work / 'rejected.cxc'
            _, err = run(assembler, ['beat-us', *call, '--encoding', 'capsule.5'], work, 2)
            assert b'explicitly selected source-json' in err and not call[5].exists()
            _, err = run(assembler, ['beat-us', *call[:2], *call[4:], '--encoding', 'capsule.5'], work, 2)
            assert b'Missing required' in err and not call[5].exists()

        # Remove a transitive file, rehash the manifest and verify the exact failure layer.
        with zipfile.ZipFile(base_v2) as archive:
            missing_entries = {name: archive.read(name) for name in archive.namelist()
                               if name not in {'cuexis.cxc.json', 'assets/textures/checker.texture.bin'}}
        incomplete = work / 'missing-leaf.cxc'
        write_candidate(incomplete, missing_entries)
        call = common.copy()
        call[1], call[5] = incomplete, work / 'rejected.cxc'
        _, err = run(assembler, ['beat-us', *call, '--encoding', 'capsule.5'], work, 2)
        assert b'cxc.entry.missing' in err and not call[5].exists()
        for i, codec in enumerate(expected):
            generation = work / ('generation-' + codec)
            fs = common.copy()
            fs[5], fs[7] = generation, 'filesystem'
            extra = ['--graph-budget', budget] if codec == 'graph.2' else []
            run(assembler, ['beat-us', *fs, '--encoding', codec, *extra], work, 0)
            directory, = generation.rglob('cuexis.gameplay-entry.v2.json')
            assert json.loads(directory.read_bytes()) == {'entries': [rows[i]]}
            assert hashlib.sha256((directory.parent / rows[i]['path']).read_bytes()).hexdigest() == expected[codec]
        collision = common.copy()
        collision[1], collision[5] = selected_output, work / 'collision.cxc'
        out, err = run(assembler, ['beat-us', *collision, '--encoding', 'capsule.5'], work, 2)
        assert b'collides' in err and not collision[5].exists()

        # Explicit selection of a non-first source must keep all original rows and publish
        # only that source's suffixed carriers. No bootstrap/default selection is allowed.
        multi_base = work / 'multi-source.cxc'
        hard_path = candidate_source_base(multi_base, second_source=True)
        multi_output = work / 'multi-output.cxc'
        multi = common.copy()
        multi[1], multi[3], multi[5] = multi_base, hard_path, multi_output
        out, _ = run(assembler, ['beat-us', *multi, '--encoding', 'both',
                                 '--graph-budget', budget], work, 0)
        hard_rows = json.loads(out)['entries']
        assert [r['path'] for r in hard_rows] == [hard_path + '.' + r['encoding'] for r in hard_rows]
        with zipfile.ZipFile(multi_output) as archive, zipfile.ZipFile(multi_base) as base_archive:
            project = json.loads(archive.read('cuexis.project.json'))
            original = json.loads(base_archive.read('cuexis.project.json'))
            original_rows = original['extensions']['cuexis.gameplay-entry.v2']['entries']
            assert original_rows[-1]['path'] == hard_path
            assert project['entry'] == original['entry']
            assert project['extensions']['cuexis.gameplay-entry.v2']['entries'] == sorted(
                original_rows + hard_rows, key=lambda row: row['path'])
            assert all(source_path + '.' + codec not in archive.namelist() for codec in expected)

        # A malformed later source rejects the package before a valid first source can run.
        with zipfile.ZipFile(multi_base) as archive:
            broken_entries = {name: archive.read(name) for name in archive.namelist()
                              if name != 'cuexis.cxc.json'}
        project = json.loads(broken_entries['cuexis.project.json'])
        broken_entries[hard_path] = b'{}'
        project['extensions']['cuexis.gameplay-entry.v2']['entries'][-1]['artifactIdentity'] = hashlib.sha256(b'{}').hexdigest()
        broken_entries['cuexis.project.json'] = json.dumps(project).encode()
        broken_base = work / 'broken-non-first.cxc'
        write_candidate(broken_base, broken_entries)
        multi[1], multi[3] = broken_base, source_path
        multi_output.write_bytes(sentinel)
        out, err = run(assembler, ['beat-us', *multi, '--encoding', 'capsule.5'], work, 2)
        assert not out and b'chart.' in err and multi_output.read_bytes() == sentinel


if __name__ == '__main__':
    main(*(Path(arg).resolve(strict=True) for arg in sys.argv[1:]))
