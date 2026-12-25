"""Build Pulse Weave inside this directory. No engine, speaker or window required."""
import argparse
from copy import deepcopy
from fractions import Fraction
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import sys
import wave
from zipfile import ZipFile, ZipInfo

from music import KEYS, RATE, SECONDS, notes, render

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools/practice"))
from make_entity_practice_chart import FONT, material, mesh

CHART = HERE / "chart_examples_Chart_v5_Gameplay_v3.cuexis.chart.json"
ENTRY = "assets/charts/" + CHART.name
EXT = "cuexis.gameplay-entry.v2"
AUDIO = "assets/audio/weave.wav"
PACKAGE = HERE / "chart_examples_Chart_v5_Gameplay_v3.source.cxc"
LINE, SPEED = -1.36, 1.125
X = dict(zip(KEYS, (-1.2, -.4, .4, 1.2)))
COLORS = dict(D="47caff", F="58f3ca", J="ffbe67", K="ef89dd",
              snow="f0faff", miss="ff464b", ink="090e21", rail="152040", seam="30416a")


def enc(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode()


def beat(b):
    q = Fraction(b)
    return dict(numerator=q.numerator, denominator=q.denominator)


def curve(prop, start, end, a, b, slope=1):
    return dict(property="transform." + prop, startBeat=beat(start),
                durationBeats=beat(end-start), startValue=a, endValue=b,
                startSlope=slope, endSlope=slope)


def visible(when, value):
    return dict(property="render.visible", beat=beat(when), value=value)


def geometry():
    yield "quad", mesh([(-.5, -.5, 1, 1)])
    yield "shuttle", mesh([(-.5, -.28, 1, .56), (-.38, -.5, .76, .22), (-.38, .28, .76, .22)])
    yield "flash", mesh([(x, -.5, .045, 1) for x in (-.5, .455)] +
                        [(x, y, .18, .095) for x in (-.5, .32) for y in (-.5, .405)])
    yield "cross", mesh([(i*.18-.05, s*i*.18-.05, .14, .14)
                         for i in range(-3, 4) for s in (-1, 1) if i or s > 0])
    font = {**FONT, "W": [17, 17, 17, 21, 21, 21, 10]}
    for text in [*KEYS, "PULSE WEAVE"]:
        yield text.replace(" ", ""), mesh([
            (i*6+x-(len(text)*6-1)/2, 2.5-y, .92, .92)
            for i, letter in enumerate(text) for y, row in enumerate(font[letter])
            for x in range(5) if row & (16 >> x)])


def scene():
    objects, behaviors, targets = [], [], {}

    def put(name, x, y, z, w, h, tint, shape="quad", events=(), steps=(), at=None):
        uid = f"01a28d63-45cc-78aa-9801-{len(objects)+1:012x}"
        parts = {
            "cuexis.transform": dict(version=1, position=[x, y, z],
                                     scale=[w, h, 1], rotation=[0, 0, 0, 1]),
            "cuexis.renderable": dict(version=1, mesh=dict(domain="asset", id="mesh."+shape),
                                      material=dict(domain="asset", id="mat."+tint), alpha=255),
        }
        if at is None:
            parts["cuexis.element"] = dict(version=1)
        else:
            parts["cuexis.note"] = dict(version=1, beat=beat(at))
        if events or steps:
            behaviors.append(dict(id=name, type="behavior.event", version=2,
                                  events=list(events), stepEvents=list(steps)))
            parts["cuexis.behavior"] = dict(version=1, behavior=dict(domain="behavior", id=name))
        objects.append(dict(id=uid, name=name, parent=None, components=parts, extensions={}))
        return uid

    put("night", 0, 0, -.6, 14, 7, "ink")
    put("title", 0, 2.43, 0, .047, .047, "snow", "PULSEWEAVE")
    put("ruler", 0, -2.49, 0, 3.2, .018, "seam")
    put("thread", -1.6, -2.49, .015, .1, .065, "snow",
        events=[curve("position.x", 0, 128, -1.6, 1.6)])
    for i, b in enumerate((8, 32, 56, 80, 88, 112)):
        put(f"section{i}", -1.6+b/40, -2.49, .008, .022, .075, "DFJKDJ"[i])
    for key, x in X.items():
        put("lane"+key, x, .29, -.05, .762, 3.62, "rail")
        put("sock"+key, x, -2.17, 0, .47, .026, key)
        put("letter"+key, x, -1.88, 0, .056, .056, key, key)
        # Only GameplayOverride can reveal these objects.
        for tag, y, w, h, tint, shape in [
                ("hit", LINE, .735, .38, key, "flash"),
                ("exact", -2.29, .25, .05, "snow", "shuttle"),
                ("miss", -1.62, .14, .14, "miss", "cross")]:
            targets[key, tag] = put(tag+key, x, y, .065, w, h, tint, shape,
                                    steps=[visible(0, False)])
    put("strike", 0, LINE, .008, 3.39, .026, "snow")

    # Two shuttles pass one another on each side. The warp tightens in the fast section.
    turns = [*range(0, 56, 2), *range(56, 80), *range(80, 129, 2)]
    for side, sign in enumerate((-1, 1)):
        for i, tint in enumerate(("DF", "KJ")[side]):
            def edge(n):
                return sign * (1.92 if (n+i) % 2 else 2.53)
            events = [curve("position.x", b, end, edge(n), edge(n+1), 0)
                      for n, (b, end) in enumerate(zip(turns, turns[1:]))]
            events += [curve("position.y", b, b+4, -.95 if n%2 else 1.55,
                             1.55 if n%2 else -.95, 0) for n, b in enumerate(range(0, 128, 4))]
            put("loom"+tint, edge(0), 1.55, -.12 + i*.05, .19, .12, tint, "shuttle", events)
        for t in range(9):
            put(f"tick{side}x{t}", sign*2.28, -.95+t*.3125, -.25,
                .26 if t%4 == 0 else .085, .02, "seam")
        pulses = [curve("scale", b, b+.5, [.7, .06, 1], [.1, .06, 1], 0)
                  for b in range(128)]
        put(f"beat{side}", sign*2.23, LINE, 0, .1, .06, "snow", events=pulses)

    owners = []
    for i, (b, k, hold) in enumerate(notes()):
        def cap(name, time, tail=False):
            spawn, finish = time-3, time+.25
            return put(name, X[k], LINE+3*SPEED, .03, .63 if not tail else .55,
                       .16 if not tail else .09, "snow" if tail else k, "shuttle",
                       [curve("position.y", spawn, finish, LINE+3*SPEED, LINE-.25*SPEED)],
                       [visible(0, False), visible(spawn, True), visible(finish, False)], time)
        owners.append(cap(f"note{i}", b))
        if hold:
            cap(f"tail{i}", b+hold, True)
            # Keep both ends clipped to the playfield while the ribbon enters and drains.
            end = b+hold
            times = (b-3, end-3, b, end)
            centers = (3, 3-hold/2, hold/2, 0)
            lengths = (.02, hold*SPEED, hold*SPEED, .02)
            events = []
            for j, (a, z) in enumerate(zip(times, times[1:])):
                events.append(curve("position.y", a, z, LINE+centers[j]*SPEED,
                                    LINE+centers[j+1]*SPEED))
                if lengths[j] != lengths[j+1]:
                    events.append(curve("scale", a, z, [.18, lengths[j], 1], [.18, lengths[j+1], 1]))
            put(f"ribbon{i}", X[k], LINE+3*SPEED, .015, .18, .02, k, events=events,
                steps=[visible(0, False), visible(b-3, True), visible(end, False)])
    return objects, behaviors, owners, targets


def gameplay(owners, targets):
    # Reuse the tested author envelope, domain, solver, zero-grace and pattern only.
    fixture = ROOT / "tests/playback/fixtures/compiled_hold_units.chart.json"
    game = json.loads(fixture.read_bytes())["gameplay"]
    c = game["common"]
    c.update(chartEntryId="pulse.weave", normalizationProfileToken="gameplay.normalization.beat-us.v1",
             presentationBindings=[])
    c["latePolicy"] = dict(mode="queue_next_tick", **{
        name: dict(state="measured", value=str(us)) for name, us in
        dict(windowOpenThreshold=10000, windowCloseThreshold=20000,
             finalizationWatermark=60000, maxQueueHop=30000).items()})
    c["gradeTables"] = [dict(id="main", exact=dict(startMs=-25, endMs=25),
                             intervals=[dict(grade=g, startMs=a, endMs=z) for a, z, g in
                                        [(-105, -45, "Good"), (-45, 45, "Great"), (45, 105, "Good")]])]
    c["noteTypes"][1]["gradeTables"] = [dict(phase=p, gradeTable="main") for p in ("head", "tail")]
    rules = []
    for phase in ("tap", "head", "body", "tail"):
        hits = [(None, 1)] if phase == "body" else [("Good", 2), ("Great", 3)]
        for grade, points in hits:
            rules.append(dict(phase=phase, outcome="hit", grade=grade, qualifies=True,
                              judgePoints=points, combo="increment"))
        for grade in ([None, "Good", "Great"] if phase == "tail" else [None]):
            rules.append(dict(phase=phase, outcome="miss", grade=grade, qualifies=False,
                              judgePoints=0, combo="keep"))
    c["scoreMode"] = dict(id="weave", total=1000000, mj=900000, mc=100000, onExhausted="reset",
                          comboRewards=[{"from": 1, "rewardAtFrom": 1, "slope": 1}], rules=rules)

    proto = game["requirements"].pop()
    declaration = c["declarations"].pop()
    grace = c["graceInputs"].pop()
    ranks = game["rankAssignment"]["rows"]
    ranks.clear()
    for i, (b, key, hold) in enumerate(notes()):
        r = deepcopy(proto)
        stable = dict(sourceDocumentId=game["sourceDocumentId"], declarationOrdinal=i+3)
        ident = r["identity"]
        ident.update(chartEntryId=c["chartEntryId"], invocationId=owners[i],
                     requirementLocalId=f"weft{i}")
        c["declarations"].append({**declaration, "stableId": stable, "localName": ident["requirementLocalId"]})
        c["graceInputs"].append({**grace, "requirement": stable})
        ranks.append(dict(identity=ident, priority="0", tieRank=str(i), namespace="@independent"))
        kind = "hold" if hold else "tap"
        times = dict(head=b, body=b+hold-.25, tail=b+hold) if hold else dict(tap=b)
        phases = [dict(kind=p, declarationOrdinal=j+1) for j, p in enumerate(times)]
        end = b+hold
        timing = dict(endBeat=beat(end+.25),
                      phaseTargets=[dict(phase=p, beat=beat(t)) for p, t in times.items()],
                      successWindows=[dict(phase=p, startMs=-105, endMs=105) for p in phases])
        if hold:
            # Hold acquisition and release each get at least 105 ms on either side.
            timing["body"] = dict(startBeat=beat(b+.25), endBeat=beat(times["body"]))
            timing["successWindows"][1].update(startMs=int((.5-hold)*500), endMs=0)
        binding = r["atomBindings"][0]
        binding["channelToken"] = "lane." + key.lower()
        if hold:
            r["atomBindings"].append({**binding, "atomRef": "atom.up", "tailOnly": True, "action": "release"})
        r.update(stableId=stable, phases=phases, requiresReleaseTailSemantics=bool(hold),
                 noteType=kind, timing=timing, gradeTables=c["noteTypes"][int(bool(hold))]["gradeTables"],
                 scoring=[dict(phase=p, unit=f"u{i}.{p}") for p in times])
        r["measure"]["components"] = [
            dict(phase=p, categoryToken="hold_"+p if hold else "tap", gradeTokens=[]) for p in times]
        for p, t in times.items():
            if p == "body":
                continue
            for tag in ("hit", "miss", "exact"):
                name = f"b{i}.{p}.{tag}"
                c["factBindings"].append(name)
                r["factBindingRefs"].append(name)
                us = int(t*500000)
                c["presentationBindings"].append(dict(
                    bindingId=name, source=ident, phase=p, outcome="miss" if tag == "miss" else "hit",
                    timing="exact" if tag == "exact" else "any", target=targets[key, tag], visible=True,
                    start=us-105000, end=us+260000, aggregation="any", groupMembers=[]))
        game["requirements"].append(r)
    return game


def chart():
    objects, behaviors, owners, targets = scene()
    return dict(format="cuexis.chart", version=5, chartId="01a28d63-45cc-78aa-9801-badabead0001",
                metadata=dict(title="Chart v5 / Gameplay v3 示例 · 脉织"), parameters=[],
                timing=dict(offsetMs=0, defaultBpm=120, tempoEvents=[], stops=[]),
                camera=dict(type="perspective", fovY=60, near=.1, far=100,
                            defaultTransform=dict(position=[0, 0, 5], rotation=[0, 0, 0, 1], scale=[1, 1, 1])),
                audio=dict(version=1, mainMusic=dict(domain="asset", id="audio.main")),
                templates=[], behaviors=behaviors, animationTemplateImports=[], animationClips=[],
                objects=objects, gameplay=gameplay(owners, targets),
                requiredExtensions=[dict(id="cuexis.gameplay.v3", version=3)], extensions={})


def package(source):
    files, assets = {ENTRY: source}, []

    def asset(uid, kind, path, payload):
        files["assets/"+path] = payload
        assets.append(dict(id=uid, type=kind, source=path, dependencies=[]))

    for uid, data in geometry():
        asset("mesh."+uid, "mesh", f"meshes/{uid}.mesh.bin", data)
    for uid, color in COLORS.items():
        rgb = [(i / 255)**2.2 for i in bytes.fromhex(color)]
        asset("mat."+uid, "material", f"materials/{uid}.material.bin", material(rgb))
    asset("audio.main", "audio", "audio/weave.wav", render())
    files["assets/cuexis.asset-index.json"] = enc(dict(
        format="cuexis.asset-index", version=2, assets=sorted(assets, key=lambda x: x["id"]), extensions={}))
    row = dict(format="cuexis.gameplay-entry", version=2, path=ENTRY, playback=True, entryKind="chart",
               encoding="source-json", compilerProfile="gameplay.author.beat-us.v1",
               artifactIdentity=sha256(source).hexdigest())
    files["cuexis.project.json"] = enc(dict(
        format="cuexis.project", version=1, projectId="01a28d63-45cc-78aa-9801-badabead0002",
        assetRoots=[dict(id="main", path="assets")], entry=dict(chart=dict(root="main", path=ENTRY[7:])),
        extensions={EXT: dict(entries=[row])}))
    manifest = dict(format="cuexis.cxc", version=1, project="cuexis.project.json",
                    requiredExtensions=[dict(id=EXT, version=2)], extensions={},
                    entries=[dict(path=name, byteCount=len(data), sha256=sha256(data).hexdigest())
                             for name, data in sorted(files.items())])
    out = BytesIO()
    with ZipFile(out, "w") as z:
        for name, data in [("cuexis.cxc.json", enc(manifest)), *sorted(files.items())]:
            info = ZipInfo(name)
            info.create_system = 0
            z.writestr(info, data)
    return out.getvalue()


def check(source, data, validate):
    doc = json.loads(source)
    game = doc["gameplay"]
    common = game["common"]
    reqs = game["requirements"]
    rank = game["rankAssignment"]["rows"]
    objects = {o["id"]: o for o in doc["objects"]}
    behaviors = {b["id"]: b for b in doc["behaviors"]}
    bindings = {b["bindingId"]: b for b in common["presentationBindings"]}
    assert len(doc["objects"]) == len(objects) and len(behaviors) == len(doc["behaviors"])
    assert len(bindings) == len(common["factBindings"]) == len(common["presentationBindings"])
    assert set(bindings) == set(common["factBindings"]) == {v for r in reqs for v in r["factBindingRefs"]}
    assert len(reqs) == len(rank) == len(common["graceInputs"]) == len(list(notes()))
    assert len({x["tieRank"] for x in rank}) == len(reqs)
    assert len({s["unit"] for r in reqs for s in r["scoring"]}) == sum(len(r["phases"]) for r in reqs)
    assert len({enc(r["stableId"]) for r in reqs}) == len(reqs)

    def number(q):
        return Fraction(q["numerator"], q["denominator"])

    for behavior in behaviors.values():
        until = {}
        for e in behavior["events"]:
            start = number(e["startBeat"])
            assert start >= until.get(e["property"], 0)
            assert 0 <= e["startSlope"] + e["endSlope"] <= 3
            until[e["property"]] = start + number(e["durationBeats"])
            assert start < until[e["property"]] <= SECONDS*2
        steps = [number(e["beat"]) for e in behavior["stepEvents"]]
        assert steps == sorted(set(steps))

    config = json.loads((ROOT / "tests/player/fixtures/realtime-carrier/frozen-resume-configuration.json")
                        .read_bytes())["configuration"]
    assert config["testOnly"] and config["engine"][4] == common["executionProfile"]
    assert config["session"][2] == common["normalizationProfileToken"]
    assert config["sourceClass"] == "keyboard"
    assert {r["domainBinding"] for r in reqs} == {d["id"] for d in config["domains"]}
    mode = common["scoreMode"]
    assert mode["mj"] + mode["mc"] == mode["total"]
    scores = {(s["phase"], s["outcome"], s["grade"]): s for s in mode["rules"]}
    assert len(scores) == len(mode["rules"])
    for p in ("tap", "head", "body", "tail"):
        for g in ([None] if p == "body" else ["Good", "Great"]):
            assert scores[p, "hit", g]["qualifies"]
        for g in ([None, "Good", "Great"] if p == "tail" else [None]):
            assert not scores[p, "miss", g]["qualifies"]

    def check_cap(obj, t, k):
        parts = obj["components"]
        assert parts["cuexis.transform"]["position"][0] == X[k]
        assert number(parts["cuexis.note"]["beat"]) == t
        move, = behaviors[parts["cuexis.behavior"]["behavior"]["id"]]["events"]
        u = (t-number(move["startBeat"]))/number(move["durationBeats"])
        assert 0 < u < 1 and move["startSlope"] == move["endSlope"] == 1
        assert abs(move["startValue"]*(1-u)+move["endValue"]*u-LINE) < 1e-6

    last, moments = {}, {}
    for i, (b, key, hold) in enumerate(notes()):
        r = reqs[i]
        assert b-last.get(key, 0) >= .75, (key, b)
        last[key] = b+hold
        moments.setdefault(b, []).append(key)
        assert r["identity"] == rank[i]["identity"]
        assert r["stableId"] == common["graceInputs"][i]["requirement"] == common["declarations"][i+2]["stableId"]
        assert [v["action"] for v in r["atomBindings"]] == (["press", "release"] if hold else ["press"])
        assert all(v["channelToken"] == "lane."+key.lower() and v["domainToken"] == r["domainBinding"]
                   for v in r["atomBindings"])
        check_cap(objects[r["identity"]["invocationId"]], b, key)
        timing = r["timing"]
        times = {p["phase"]: number(p["beat"]) for p in timing["phaseTargets"]}
        assert times["head" if hold else "tap"] == b
        assert number(timing["endBeat"]) > b+hold+.21
        if hold:
            check_cap(next(o for o in objects.values() if o["name"] == f"tail{i}"), b+hold, key)
            assert times["tail"] == b+hold and r["atomBindings"][1]["tailOnly"]
            body = timing["body"]
            assert b+.21 < number(body["startBeat"]) < times["body"] == number(body["endBeat"])
            assert times["body"] < times["tail"]-.21
            win = timing["successWindows"][1]
            assert (times["body"] - number(body["startBeat"]))*500 == -win["startMs"] and win["endMs"] == 0
        for name in r["factBindingRefs"]:
            row = bindings[name]
            assert row["source"] == r["identity"]
            assert row["start"] <= times[row["phase"]]*500000 < row["end"]
            obj = objects[row["target"]]
            assert obj["name"] == name.split(".")[-1]+key
            assert behaviors[obj["name"]]["stepEvents"] == [visible(0, False)]
            assert row["visible"] and row["phase"] in {p["phase"] for p in r["gradeTables"]}

    def phrase(start):
        return [(t-start, k, h) for t, k, h in notes() if start <= t < start+24]
    assert phrase(8) == phrase(88)

    with ZipFile(BytesIO(data)) as z:
        assert z.testzip() is None and z.read(ENTRY) == source
        manifest = json.loads(z.read("cuexis.cxc.json"))
        project = json.loads(z.read("cuexis.project.json"))
        index = json.loads(z.read("assets/cuexis.asset-index.json"))
        directory = project["extensions"][EXT]
        assert directory["entries"][0]["artifactIdentity"] == sha256(source).hexdigest()
        assert sorted(z.namelist()) == sorted(["cuexis.cxc.json"]+[e["path"] for e in manifest["entries"]])
        for e in manifest["entries"]:
            payload = z.read(e["path"])
            assert len(payload) == e["byteCount"] and sha256(payload).hexdigest() == e["sha256"]
        resources = {o["components"]["cuexis.renderable"][p]["id"] for o in objects.values()
                     for p in ("mesh", "material")} | {doc["audio"]["mainMusic"]["id"]}
        assert resources == {a["id"] for a in index["assets"]}
        assert all(z.getinfo("assets/"+a["source"]).file_size <= 1 << 20 for a in index["assets"])
        with wave.open(BytesIO(z.read(AUDIO))) as wav:
            assert wav.getparams()[:4] == (1, 2, RATE, RATE*SECONDS)
            pcm = wav.readframes(RATE*SECONDS)
            assert pcm[4*RATE*2:16*RATE*2] == pcm[44*RATE*2:56*RATE*2]
        if validate:
            import subprocess
            cases = {"candidate/cuexis.chart.beat-us.v5.schema.json": doc,
                     "candidate/cuexis.gameplay-author.beat-us.v3.schema.json": game,
                     "candidate/cuexis.gameplay-entry.v2.schema.json": directory,
                     "cuexis.project.v1.schema.json": project, "cuexis.cxc.v1.schema.json": manifest,
                     "cuexis.asset-index.v2.schema.json": index}
            subprocess.run(["node", HERE/"schema.cjs"], input=enc(cases), check=True)
    holds = sum(r["noteType"] == "hold" for r in reqs)
    print(f"{SECONDS}s | {len(reqs)-holds} taps + {holds} holds |",
          sum(len(v)>1 for v in moments.values()), "chords |",
          len(objects), "objects |", len(behaviors), "behaviors |", len(bindings), "bindings")
    print("source CXC sha256", sha256(data).hexdigest())


def records(value, depth=0):
    # One line per record; keep small structures together.
    if isinstance(value, dict) and depth < 3:
        rows = [enc(k)+b": "+records(v, depth+1) for k, v in value.items()]
        left, right = b"{", b"}"
    elif isinstance(value, list) and len(value) > 3:
        rows = [enc(x) for x in value]
        left, right = b"[", b"]"
    else:
        return enc(value)
    pad = b"\n"+b"  "*depth
    return left + (pad+b"  "+(b","+pad+b"  ").join(rows)+pad if rows else b"") + right


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="compare against files without writing")
    parser.add_argument("--schema", action="store_true", help="also run Ajv 8 from the local Node environment")
    args = parser.parse_args()
    if not __debug__:
        parser.error("do not use -O: assertions are required")
    source = records(chart()) + b"\n"
    data = package(source)
    check(source, data, args.schema)
    if args.check:
        assert json.loads(CHART.read_bytes()) == json.loads(source), "chart differs"
        assert PACKAGE.read_bytes() == data, "package differs"
        print("OK: chart and deterministic source CXC match")
    else:
        CHART.write_bytes(source)
        PACKAGE.write_bytes(data)
