"""Stage 7-RR 真机验证。逐项启动普通 Player，记录人工判断，不自动接受阶段。"""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

from device_playback_fixture import DESCRIPTION, ROOT, make_package


OUTPUT = ROOT / "out/review/stage-07-rr/device"
DEFAULT_PLAYER = ROOT / "out/build/candidate-debug/bin/cuexis_player.exe"
CASES = {
    "1": ("音画同步", [
        ("窗口", "听几拍，空格暂停再恢复，按 R 重开。检查暂停静音、恢复无重复起音或跳拍、重开后落点与节拍同步。")]),
    "2": ("窗口恢复", [
        ("窗口", "播放时最小化再恢复，观察首帧。再用空格暂停后最小化、恢复，确认保持静音暂停，再按空格继续。"
               "检查抢跑、黑屏、旧帧和输入响应。再试暂停后最小化；最小化时收不到后台 F5 属于正常，"
               "恢复窗口并让 Player 重新获得焦点后再按 F5，检查是否保持静音暂停。")]),
    "3": ("重开与重载", [
        ("窗口", "确认 A 后保持 Player 打开，Alt+Tab 回到这里，按提示逐步换包。换为 B 后必须先按 R，"
               "观察是否仍为青色 A、日志记录 retry，再按 F5。请勿自行修改文件。")]),
    "4": ("真实设备与显示", [
        ("窗口", "拖动窗口边缘缩放。确认正从可安全断开的系统默认设备出声，再断开、恢复；切换音频设备时的短暂停顿已由 owner 接受，无需优化。"
               "留意输出是否切换。若进程退出请记录异常，恢复设备后继续下一轮。"
               "记录输出设备、缩放比、残音、偏移、其他卡顿、是否自行播放、退出和恢复情况。无法断开请记未测。"),
        ("全屏", "确认默认音频设备已恢复，重新启动全屏，检查声音、画面位置和退出。窗口和全屏分别启动，请注明恢复情况。")]),
    "5": ("启动清屏", [
        ("窗口", "从出窗开始观察首帧，再拖动窗口缩放。留意残影、闪烁、首帧错位或长时间黑屏。"),
        ("全屏", "新进程全屏启动，再观察出窗到首帧。两轮不覆盖进程内全屏切换。")]),
    "6": ("普通播放定位与结束", [
        ("窗口", "播放几秒后按 → 前进 5 秒，按 ← 后退 5 秒。对照画面和声音，等到 30 秒自然结束。记录结束位置及残音。"),
        ("窗口", "另起一局，播放中按 S 停止，听有无残音。按空格再次播放，记录停止时间点和再播放表现。")]),
}
SWAPS = [
    ("B", "回 Player 先按 R（不要直接按 F5），观察是否仍为青色 A、日志记录 retry；确认后再按 F5，应为橙色 B 且暂停。"
          "按空格继续听低音，再切回这里。"),
    ("无效", "回 Player 按 F5 重载无效包，应以错误页替换旧帧，并显示 F5 重试和 Esc 退出提示。先不要按 Esc，"
             "继续按 F5 重试，仍应显示该提示；确认后保持窗口打开，再切回这里。"),
    ("A", "回 Player 按 F5 恢复有效 A，应由错误页恢复播放画面并静音暂停。按空格继续，确认声音和画面，再按 Esc 退出。"),
]


def now():
    return datetime.now().astimezone().isoformat(timespec="seconds")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def replace(path, data):
    temp = path.with_suffix(path.suffix + ".tmp")
    temp.write_bytes(data)
    temp.replace(path)


def identify(player, packages):
    if not player.is_file():
        raise ValueError(f"未找到 {player}。请先构建 cuexis_player，或用 --player 指定本轮 Player。")
    subprocess.run([player, "--help"], cwd=player.parent, stdout=subprocess.DEVNULL,
                   check=True, timeout=10)
    cache = player.parent.parent / "CMakeCache.txt"
    config = {}
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            key = line.partition(":")[0]
            if key in ("CMAKE_BUILD_TYPE", "CUEXIS_LIBRARY_TYPE", "CUEXIS_VERSION_SUFFIX"):
                config[key] = line.partition("=")[2]
    try:
        head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True,
                                       stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        head = "未知"
    return dict(player=str(player), sha256=sha(player.read_bytes()), config=config,
                git_head=head, system=platform.platform(), content=DESCRIPTION,
                packages={k: sha(v) for k, v in packages.items()})


def check(player, packages):
    validator = player.with_name("cuexis_cxc_validate.exe")
    if not validator.is_file():
        raise ValueError(f"未找到包校验器 {validator}，无法完成预检。")
    with tempfile.TemporaryDirectory() as temp:
        for key in ("A", "B"):
            path = Path(temp) / f"{key}.cxc"
            path.write_bytes(packages[key])
            subprocess.run([validator, "--input", path.name], cwd=temp, check=True, timeout=20)
    print("Player 帮助和 A/B 包预检通过。未启动播放，未生成真机结论。")


def statuses(record):
    latest = dict.fromkeys(CASES, "未测")
    for attempt in record["attempts"]:
        latest[attempt["case"]] = attempt["result"]
    return latest


def save(folder, record):
    record["latest"] = statuses(record)
    replace(folder / "record.json", json.dumps(record, ensure_ascii=False, indent=2).encode("utf-8"))
    info = record["build"]
    lines = ["# Stage 7-RR 真机记录", "", "仅记录人工观察，阶段接受需另行裁决。",
             "", f"- 开始时间 {record['created']}", f"- 设备与缩放 {record['device']}",
             f"- 系统 {info['system']}", f"- 工作区 HEAD `{info['git_head']}`",
             f"- Player `{info['player']}`，配置 `{info['config']}`", f"- SHA-256 `{info['sha256']}`",
             f"- {info['content']}", "- 窗口与全屏分进程启动，未覆盖进程内全屏切换。",
             "", "## 各项最近一次记录", ""]
    for key, status in record["latest"].items():
        lines.append(f"- {key}. {CASES[key][0]}　**{status}**")
    for item in record["attempts"]:
        lines.extend(["", f"## {item['start']}　{item['title']}　{item['result']}", "",
                      f"备注　{item['notes'] or '无'}", ""])
        for run in item["runs"]:
            lines.append(f"- {run['mode']}　{run['step']}  ")
            lines.append(f"  [日志]({run['log']})　退出码 `{run['exit']}`　{run.get('issue', '')}")
            for event in run.get("events", []):
                lines.append(f"  - `{event}`")
            for change in run["changes"]:
                lines.append(f"  - {change['time']}　换为 {change['variant']}。{change['step']}")
    replace(folder / "report.md", ("\n".join(lines) + "\n").encode("utf-8"))


def session(output, build):
    output.mkdir(exist_ok=True, parents=True)
    last = max(output.glob("*/record.json"), default=None, key=lambda p: p.stat().st_mtime)
    if last:
        record = json.loads(last.read_text(encoding="utf-8"))
        if record["build"] == build:
            print(f"上次记录 {last.parent.name}　{record['device']}")
            if input("回车继续上次记录，输入 N 新建一轮 > ").strip().lower() != "n":
                return last.parent, record
    device = ""
    while not device:
        device = input("请输入音频输出、显示器和系统缩放比（如 USB 耳机，内屏，125%） > ").strip()
    folder = output / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    folder.mkdir()
    return folder, dict(created=now(), device=device, build=build, attempts=[])


def change_source(proc, path, packages, run, persist):
    for variant, step in SWAPS:
        if proc.poll() is not None:
            return
        if input(f"在此回车换为 {variant}，输入 Q 中断换包 > ").strip().lower() == "q":
            break
        if proc.poll() is not None:
            return
        replace(path, packages[variant])
        run["changes"].append(dict(variant=variant, time=now(), step=step))
        persist()
        print(step)
    print("完成后请在 Player 中按 Esc 退出。")


def play(folder, record, packages, item, mode, step):
    def persist():
        save(folder, record)

    take = folder / f"{len(record['attempts']):02d}-case{item['case']}-{len(item['runs']) + 1}"
    take.mkdir()
    preferences = dict(format="cuexis.player-preferences", version=1, windowWidth=960,
                       windowHeight=540, fullscreen=mode == "全屏", vsync=True, gain=.35,
                       audioDeviceProfileId="system-default")
    (take / "Cuexis").mkdir()
    (take / "Cuexis/preferences.json").write_text(json.dumps(preferences), encoding="utf-8")
    source = take / "current.cxc"
    replace(source, packages["A"])
    log = take / "player.log"
    command = [record["build"]["player"], "--cxc", source.name, "--mode", "audio"]
    run = dict(mode=mode, step=step, command=command, cwd=str(take), start=now(),
               log=log.relative_to(folder).as_posix(), exit=None, changes=[])
    item["runs"].append(run)
    persist()
    # The child sees a private Cuexis/preferences.json, even in a non-ASCII checkout.
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("CUEXIS_", "SDL_"))}
    env.update(APPDATA=".", XDG_CONFIG_HOME=".")
    try:
        with log.open("wb") as stream:
            proc = subprocess.Popen(command, cwd=take, env=env, stdin=subprocess.DEVNULL,
                                    stdout=stream, stderr=subprocess.STDOUT)
            try:
                if item["case"] == "3":
                    change_source(proc, source, packages, run, persist)
                run["exit"] = proc.wait()
            finally:
                if proc.poll() is None:
                    proc.kill()
                    run["exit"] = proc.wait()
        text = log.read_text(encoding="utf-8", errors="replace")
        expected = "fullscreen" if preferences["fullscreen"] else "windowed"
        if run["exit"] != 0 or f", {expected}, audio open" not in text or "first_frame_presented" not in text:
            run["issue"] = "请核对退出码、实际窗口、音频设备与首帧日志。"
        elif item["case"] == "3" and len(run["changes"]) != len(SWAPS):
            run["issue"] = "换包步骤未完成。"
        tags = ("[player.input]", "[player.command]", "[player.lifecycle.", "Effective window", "[error]")
        run["events"] = [line.split(" ", 1)[0] + " " + line.split("[Cuexis Player] ")[-1]
                         for line in text.splitlines() if any(tag in line for tag in tags)]
        for event in run["events"]:
            print(event)
        if item["case"] in ("1", "2", "3", "6") and "[player.input]" not in text:
            print("日志中没有成功的按键操作。请检查 Player 窗口焦点，记录异常或重新测试。")
    except OSError as error:
        run["issue"] = str(error)
    finally:
        run["end"] = now()
        persist()
        source.unlink(missing_ok=True)
    print(f"退出码 {run['exit']}　日志 {log}")
    if "issue" in run:
        print(run["issue"])
        return False
    return True


def attempt(folder, record, packages, key):
    title, steps = CASES[key]
    item = dict(case=key, title=title, start=now(), runs=[], result="未测", notes="")
    print(f"\n{key}. {title}　共 {len(steps)} 轮。每轮结束在 Player 中按 Esc 退出。")
    complete = True
    for index, (mode, step) in enumerate(steps, 1):
        print(f"\n{index}/{len(steps)}　{mode}　{step}")
        if input("回车启动，Q 返回 > ").strip().lower() == "q":
            if not item["runs"]:
                return
            complete = False
            break
        if not item["runs"]:
            record["attempts"].append(item)
        if not play(folder, record, packages, item, mode, step):
            complete = False
            if key != "4" or index != 1:
                break
            print("本轮日志已保存。恢复设备后可继续全屏检查，首次退出情况请记入备注。")
    choices = {"2": "异常", "3": "未测", "": "未测"}
    if complete:
        choices["1"] = "通过"
    else:
        print("本次未完成全部步骤，请记录异常或保留未测。")
    if any("issue" in run for run in item["runs"]):
        del choices[""]
    while True:
        prompt = ("1 全部通过　" if complete else "") + "2 异常　3 未测"
        answer = input(prompt + ("（默认）" if "" in choices else "") + " > ").strip()
        if answer in choices:
            break
    notes = input("备注（实际操作、异常现象、时间点或未测原因） > ").strip()
    item.update(result=choices[answer], notes=notes, end=now())
    save(folder, record)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--player", type=Path, default=DEFAULT_PLAYER, help="指定本轮 cuexis_player.exe")
    parser.add_argument("--output", type=Path, default=OUTPUT, help="记录根目录")
    parser.add_argument("--check", action="store_true", help="只检查 Player 与 A/B 包，不打开播放窗口")
    args = parser.parse_args()
    player = args.player.resolve()
    print(f"Stage 7-RR 真机验证　{player}", flush=True)
    packages = {key: make_package(key) for key in "AB"}
    packages["无效"] = b"invalid CXC for manual reload check\n"
    build = identify(player, packages)
    if args.check:
        check(player, packages)
        return
    print(DESCRIPTION)
    print("每项按实际覆盖记录。步骤未完成选未测，遇到问题选异常。")
    print("请先调低系统音量并选择常用默认输出。每次启动会自动播放。先点击 Player 窗口再用键盘；"
          "最小化时收不到后台 F5 属于正常，恢复窗口获得焦点后再按 F5。空格暂停或继续，Esc 退出。")
    folder, record = session(args.output.resolve(), build)
    save(folder, record)
    while True:
        print(f"\n记录　{folder / 'report.md'}")
        current = statuses(record)
        for key, status in current.items():
            print(f"  {key}  {status}　{CASES[key][0]}")
        key = input("选 1–6 开始或重测，回车选首个未测项，O 打开记录目录，Q 保存退出 > ").strip().lower()
        if key == "q":
            return
        if key == "o":
            os.startfile(folder)
            continue
        if not key:
            key = next((k for k, status in current.items() if status == "未测"), None)
        if key in CASES:
            attempt(folder, record, packages, key)


if __name__ == "__main__":
    try:
        main()
    except (EOFError, KeyboardInterrupt):
        print("\n已中断，已存记录保留。未确认的项目保持未测。")
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        sys.exit(f"验证工具遇到错误　{error}")
