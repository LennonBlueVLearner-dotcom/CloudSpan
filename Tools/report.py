"""Collect measured Unreal Engine runs, check consistency and build the offline project report."""
from __future__ import annotations

from pathlib import Path
import argparse
import csv
import json
import math
import re
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "Results"
DATA = RESULTS / "Data"
SCENES = RESULTS / "Screens"
NAMES = ["松针峡", "白桦渡", "侧风岭", "日落隘口"]


def check(ok, message):
    if not ok:
        raise ValueError(message)


def number(s):
    try:
        return int(s)
    except ValueError:
        try:
            return float(s)
        except ValueError:
            return s


def read_data(name):
    with (DATA / (name + ".csv")).open(encoding="utf-8-sig", newline="") as f:
        return [{k: number(v) for k, v in row.items()} for row in csv.DictReader(f)]


def write_json(file, payload):
    file.write_text(json.dumps(payload, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def collect(reports, plugin, media):
    DATA.mkdir(parents=True, exist_ok=True)
    SCENES.mkdir(parents=True, exist_ok=True)
    for mode, files in {
        "Test": ("Checks", "Route1", "Route2", "Route3", "Route4", "Sensitivity3", "Sensitivity4"),
        "InputTest": ("Crossings", "Joints", "Designs"),
        "WalkTest": ("CollisionTrace", "WalkChecks"),
        "TrailTest": ("Trail",),
        "Bench": ("Benchmark",),
        "Perf": ("Frames", "FrameSamples"),
    }.items():
        for name in files:
            shutil.copyfile(reports / ("Pack" + mode) / (name + ".csv"), DATA / (name + ".csv"))
    modes = ["Test", "InputTest", "WalkTest", "Shots", "TrailTest", "Bench", "Perf"]
    if media:
        modes += ["Movie", "TrailMovie"]
    for mode in modes:
        run = "Pack" + mode
        log = (reports.parent / (run + ".log")).read_text(encoding="utf-8-sig", errors="replace")
        check("CLOUDSPAN_PASS " + mode in log and "CLOUDSPAN_FAIL " not in log, "No successful UE run: " + run)
        if mode in ("Test", "Bench", "WalkTest"):
            continue
        events = reports / run / "Events.csv"
        with events.open(encoding="utf-8-sig", newline="") as f:
            checks = [x for x in csv.reader(f) if len(x) > 1 and x[1] == "check"]
        check(len(checks) and all(len(row) == 4 and row[3] == "1" for row in checks), "Failed event " + mode)
        match = re.search(r"CLOUDSPAN_REPLAY frames=\d+ screenshots=(\d+) actions=(\d+)", log)
        check(match and len(checks) == int(match[2]), "Mismatch between log and events for " + mode)
        check(len(list((reports / run).glob("*.png"))) == int(match[1]), "Invalid PNG count " + run)
        with (DATA / (mode + "Checks.csv")).open("w", encoding="utf-8", newline="") as f:
            w = csv.writer(f)
            w.writerow(["frame", "test", "pass"])
            w.writerows([row[0], row[2], row[3]] for row in checks)
        if mode.endswith("Movie"):
            meta = json.loads((reports / run / "CueSheet.json").read_text(encoding="utf-8"))
            check(meta["frames"] == int(match[1]) and len(meta["sounds"]) >= 4, run)
            check((RESULTS / ("Walkway.mp4" if mode == "TrailMovie" else "CloudSpan.mp4")).stat().st_size > 100000, run)
            write_json(DATA / (mode + "Cues.json"), meta)
    rates = reports / "CharacterRates" / "CharacterRates.csv"
    if not rates.is_file():
        raise ValueError("Run CheckTrailRates.ps1 with its default seven rates first.")
    shutil.copyfile(rates, DATA / "CharacterRates.csv")
    verify_rates()
    probe = json.loads(plugin.read_text(encoding="utf-8-sig"))
    write_json(DATA / "PluginCheck.json", probe)
    host = json.loads(plugin.with_name("CookedHost.json").read_text(encoding="utf-8-sig"))
    write_json(DATA / "CookedHost.json", host)
    for run, names in {
        "PackShots": ("01-Build", "03-Snap", "04-Failure", "05-After", "08-Valley", "09-Van", "10-Autumn",
                      "11-Wind", "12-Sunset", "13-Delivered", "15-Cascade", "16-Skyline"),
        "PackTrailTest": ("17-Start", "19-Break", "20-Leap", "21-Arrival", "22-Steady"),
    }.items():
        for label in names:
            image = reports / run / (label + ".png")
            with image.open("rb") as f:
                header = f.read(24)
            check(header[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", header[16:24]) == (1920, 1080), label)
            shutil.copyfile(image, SCENES / image.name)
    descriptor = (reports.parent / "PackPerf.log").read_text(encoding="utf-8-sig", errors="replace")
    adapter = re.search(r"Creating D3DDevice using adapter:.*?Description\s*:\s*([^\r\n]+)", descriptor, re.DOTALL)
    cpu = re.search(r"CPU:\s*([^,\n]+), GPU:", descriptor)
    check(adapter and cpu, "Device name not found in PackPerf.log")
    write_json(DATA / "Session.json", dict(cpu=cpu[1].strip(), gpu=adapter[1].strip(),
               engine=probe["engine"], build="Win64 Development", rhi="D3D11", media=media))


def make_routes():
    crossings, joints, parts = map(read_data, ("Crossings", "Joints", "Designs"))
    check(len(crossings) == 32, "Expected four rates by four passes by two designs")
    routes = []
    for i, label in enumerate(NAMES, 1):
        stages = [c for c in crossings if c["stage"] == i]
        rows = read_data("Route" + str(i))
        nodes = [[j["joint"], j["x_cm"], j["y_cm"], j["z_cm"], j["fixed"]] for j in joints if j["stage"] == i]
        members = [[p["member"], p["joint_a"], p["joint_b"], p["material"], p["cost"], p["max_ratio"]]
                   for p in parts if p["stage"] == i]
        reference = next(c for c in stages if c["design"] == "reference")
        fail = next(c for c in stages if c["design"] == "timber")
        span = reference["span_m"]
        x = [row["truck_x_cm"] for row in rows]
        plain = [row["bare_ratio"] for row in rows]
        safe = [row["braced_ratio"] for row in rows]
        first = next(index for index, ratio in enumerate(plain) if ratio > 1)
        peak = safe.index(max(safe))
        check(len(rows) == span * 10 + 87 and all(v == -50 * span - 430 + 10 * k for k, v in enumerate(x)), label)
        check(sum(p[4] for p in members) == reference["spent"] <= reference["budget"], label + " budget")
        check(abs(max(p[5] for p in members) - max(safe)) < 1e-7, label + " member peak")
        check(all(p[1] * 100 + p[2] == p[0] for p in members), label + " member IDs")
        for design in ("reference", "timber"):
            attempts = [c for c in stages if c["design"] == design]
            check(sorted(c["hz"] for c in attempts) == [15, 30, 60, 120], label + " rates")
            passed = design == "reference"
            for c in attempts:
                check(c["delivered"] == int(passed) and c["last_station"] == (len(rows)-1 if passed else first),
                      label + " stop " + design)
                check(c["predicted_first"] == (-1 if passed else first), label + " first unsafe")
                check(c["first_broken"] == (-1 if passed else rows[first]["bare_critical"]), label + " critical member")
                check(abs(c["actual_peak"] - (max(safe) if passed else plain[first])) < 1e-7, label + " actual")
                check(abs(c["predicted_intact_peak"] - max(safe if passed else plain)) < 1e-7, label + " intact")
        check(max(safe) <= 1 and max(plain) > 1, label)
        routes.append(dict(name=label, span=span, kg=reference["mass_kg"], wind=reference["lateral_ratio"],
                           cost=reference["spent"], budget=reference["budget"], timber=fail["spent"],
                           first=first, peak=peak, lost=fail["lost_members"], fall=fail["vehicle_fell"],
                           x0=x[0], rows=[[r["bare_ratio"], r["braced_ratio"], r["bare_critical"], r["braced_critical"]]
                                         for r in rows], nodes=nodes, members=members))
    return routes


def make_tuning(routes):
    experiments = {}
    for level in [3, 4]:
        rows = read_data("Sensitivity" + str(level))
        check(len(rows) == len({(r["wind"], r["y"], r["lower"], r["steel"]) for r in rows}) == 240, "Sensitivity")
        check(all(r["level"] == level and r["peak"] > 0 and r["critical"] >= 0 for r in rows), level)
        chosen = next(r for r in rows if r["wind"] == r["y"] == r["lower"] == 1 and
                      r["steel"] == (1 if level == 3 else 4))
        ref = routes[level - 1]
        check(chosen["cost"] == ref["cost"] and abs(chosen["peak"] - ref["rows"][ref["peak"]][1]) < 1e-6,
              "Tuning must reproduce reference design")
        experiments[level] = [[r[k] for k in ("wind", "y", "lower", "steel", "peak", "critical", "cost")] for r in rows]
    return experiments


def verify_rates():
    rows = read_data("CharacterRates")
    rates = sorted(set(r["hz"] for r in rows))
    check(rates == [20, 24, 30, 45, 50, 60, 70], "Expected character test rates")
    for hz in rates:
        group = [r for r in rows if r["hz"] == hz]
        check(sorted(r["trial"] for r in group) == ["assist", "braced", "run"], "Three modes per rate")
        for r in group:
            loss = r["trial"] == "run"
            check(r["passed"] == 1 and r["won"] == int(not loss) and r["lost"] == int(loss), r)
            check(r["jumps"] == (2 if r["trial"] == "assist" else 0), r)
            check((r["peak"] > 1) == loss and r["first"] < r["stop"], r)
    return rates


def make_trial():
    source = read_data("Trail")
    check([r["frame"] for r in source] == list(range(1, 857)), "Missing trial frame")
    trials = {}
    for key in ("run", "assist", "braced"):
        attempt = [r for r in source if r["run"] == key]
        stop = next(r for r in attempt if r["lost"] or r["won"])
        frames = [r for r in attempt if r["frame"] <= stop["frame"]]
        check(stop["won"] == (key != "run") and stop["broken"] == (key == "run"), key)
        check(stop["jumps"] == (2 if key == "assist" else 0), "Unexpected jump count")
        check(any(r["bridge_contact"] for r in frames), "No live load " + key)
        peak = max(r["ratio"] for r in frames)
        check((peak > 1) == (key == "run"), key)
        if key == "assist":
            check(any(r["feet_z_cm"] > 75 and not r["bridge_contact"] for r in frames), "No lift")
        trials[key] = dict(peak=peak, jumps=stop["jumps"], first=frames[0]["frame"], last=stop["frame"],
                           values=[[r["x_cm"], r["feet_z_cm"], r["ratio"], r["bridge_contact"]] for r in frames])
    trace = read_data("CollisionTrace")
    check(len(trace) == 280 and min(t["feet_cm"] for t in trace if t["broken"]) < -500, "Walker fall")
    check(trace[-1]["deck_instances"] == 4 and trace[-1]["break_events"] == 1 and trace[-1]["overload_events"] == 1,
          "Walker recovery")
    return trials


def timings():
    bench = read_data("Benchmark")
    frames = read_data("Frames")
    samples = read_data("FrameSamples")
    check(len(bench) == 15 and len(frames) == 3 and len(samples) == 1200, "Missing performance data")
    for row in frames:
        times = sorted(r["wall_ms"] for r in samples if r["scene"] == row["scene"])
        check(len(times) == row["count"] == 400 and times[0] > 0, "Frame count")
        for key, value in (("mean_ms", sum(times)/len(times)), ("median_ms", (times[199]+times[200])/2),
                           ("p95_ms", times[379]), ("p99_ms", times[395]), ("max_ms", times[-1])):
            check(math.isclose(row[key], value, abs_tol=.00001), row["scene"] + "/" + key)
    return bench, frames


def verify_plugins(session):
    probe = json.loads((DATA / "PluginCheck.json").read_text(encoding="utf-8-sig"))
    check(probe["mode"] == "reopen" and probe["empty_project"] and not probe["game_module"], "Probe host")
    check(probe["passes"] == len(probe["checks"]) >= 38 and all(probe["checks"].values()), "Probe checks")
    host = json.loads((DATA / "CookedHost.json").read_text(encoding="utf-8-sig"))
    check(host["engine"] == probe["engine"] == session["engine"], "Engine versions differ")
    check(host["configuration"] == "Win64 Development" and host["map"] == "/Game/QA_Standalone", "Cooked map")
    check(host["generated_target"] and not host["source_directory"] and host["game_binary"] == "WalkwayProbe.exe",
          "Expected the generated Blueprint game target")
    expected = {}
    for name in ("TwinLatch", "SpanStress", "SpanWalkway"):
        descriptor = ROOT / "Plugins" / name / (name + ".uplugin")
        info = json.loads(descriptor.read_text(encoding="utf-8-sig"))
        check(info["EnabledByDefault"] is False, "Host needs explicit opt-in for " + name)
        expected[name] = info["VersionName"]
    check(host["plugins"] == expected, "Retest the current plugin versions")
    for name in ("BP_PostBridge", "BP_FrailBridge"):
        instance = host["instances"][name]
        values = probe["measurements"][name]
        check(instance["ready"] and instance["braces"] == (name == "BP_PostBridge"), name + " flags")
        check(0 < instance["rest_ratio"] < 1 and
              abs(instance["rest_ratio"] - values["rest_ratio"]) <= 1e-6, name + " self-weight")
        check((values["midpoint_100_kg_ratio"] > 1) == (name == "BP_FrailBridge"), name + " midpoint")
    return probe, host


def solver_review(routes):
    # The pure-Python reconstruction is intentionally independent of the UE modules.
    record = json.loads((DATA / "SolverReview.json").read_text(encoding="utf-8"))
    tolerance = record["tolerance"]
    details = record["routes"]
    ensure_ids = {(d["level"], d["design"]) for d in details}
    check(len(ensure_ids) == len(details) == 8 and tolerance <= 2e-6, "Solver comparison sets")
    for result in details:
        ref = routes[result["level"] - 1]
        good = result["design"] == "reference"
        expected = None if good else ref["x0"] + 10*ref["first"]
        fine = result["first_over_1cm"]
        check(result["first_over_cm"] == expected, "First unsafe 10 cm")
        check(fine is None if good else fine is not None and fine <= expected, "First unsafe 1 cm")
        check(result["count"] == len(ref["rows"]) and result["fine_count"] == 10*(result["count"]-1)+1, "Grid")
        check(result["member_peaks"] == (len(ref["members"]) if good else 0), "Member coverage")
        check(max(result[k] for k in ["max_ratio_delta","max_member_delta","max_critical_gap"]) < tolerance,
              "Independent game model")
        check(abs(result["peak_10cm"] - max(x[int(good)] for x in ref["rows"])) < tolerance, "Route delta")
        check(result["peak_1cm"] >= result["peak_10cm"] and (result["peak_1cm"] <= 1+1e-8) == good, "Fine grid")
    fine_rows = read_data("FineVariants")
    key = lambda r: tuple(r[k] for k in ("level","wind","y","lower","steel"))
    src = {key(r): r for level in [3,4] for r in read_data("Sensitivity"+str(level))}
    check(len(fine_rows)==len({key(r) for r in fine_rows})==len(src)==record["refined"]["count"]==480, "Refined sets")
    for r in fine_rows:
        original = src[key(r)]
        check(original["cost"] == r["cost"] and original["peak"] == r["reported"], "Changed baseline")
        check(abs(original["peak"]-r["grid_10cm"])<tolerance, "Reference grid delta")
        check(abs(100*(r["grid_1cm"]-r["grid_10cm"])-r["gain_pp"])<1e-6, "Percentage points")
        check(r["changed"] == int((r["grid_1cm"]>1+1e-8)!=(r["grid_10cm"]>1+1e-8)), "Classification")
    check(sum(r["changed"] for r in fine_rows) == record["refined"]["changed"], "Classification changes")
    check(max(r["gain_pp"] for r in fine_rows) == record["refined"]["max_change_pp"], "Refined maximum")
    return record


def verify_station(probe):
    # The second host is a playable map. Verify both independent builds and the editor trace.
    station = json.loads((DATA / "StationCooked.json").read_text(encoding="utf-8-sig"))
    source = json.loads((DATA / "StationSource.json").read_text(encoding="utf-8-sig"))
    for build, built_from_source in ((station, False), (source, True)):
        check(build["plugin_source_build"] == built_from_source and not build["project_modules"] and
              build["generated_target"] and build["configuration"] == "Win64 Development" and
              build["map"] == "/Game/SpanStation/L_Inspection" and build["game_mode"] == "BP_StationMode" and
              build["pawn"] == "BP_LoadCart", "Station game or project type")
        check(re.fullmatch("[0-9a-f]{64}",build["archive_sha256"]), "Station archive digest")
    for k in ("instances","failure_waves","inputs","images","sample_frames"):
        check(station[k] == source[k], "Station source and prebuilt results: "+k)
    check(station["inputs"] == ["rest", "T", "Y", "R"] and station["images"] == ["Empty","Cargo","Unload","Rebuilt"],
          "Station snapshots")
    for name in station["images"]:
        with (SCENES / ("Station-"+name+".png")).open("rb") as f:
            header = f.read(24)
            check(header.startswith(b"\x89PNG") and struct.unpack(">II",header[-8:])==(1600,900),name)
    trace = read_data("Station")
    check([r["frame"] for r in trace] == list(range(6,829)), "Station trace")
    for key, name in (("braced","BP_PostBridge"), ("weak","BP_FrailBridge")):
        step = station["instances"][name]
        base = probe["measurements"][name]
        broken = key=="weak"
        check(step["deck_instances"] == ([4,0,0,4] if broken else [4]*4) and
              step["broken_after_input"]==[broken,broken,False], "Deck state "+name)
        check(len(step["ratios"]) == 4 and abs(step["ratios"][0]-base["rest_ratio"])<=1e-6 and
              abs(step["ratios"][1]-base["midpoint_100_kg_ratio"])<=1e-6, "Station load "+name)
        for i, frame in enumerate((36,61,99,117)):
            check(abs(trace[frame-6][key]-step["ratios"][i])<=1e-6, "Editor vs cooked "+name)
    hits = station["failure_waves"]
    check([(m["member"],m["wave"],m["cause"]) for m in hits] ==
          [(0,1,"Bending"),(3,2,"Bending"),(1,3,"Detached"),(2,3,"Detached")], "Station failure order")
    check(hits[0]["ratio"] == station["instances"]["BP_FrailBridge"]["ratios"][1] and
          hits[1]["ratio"] > hits[0]["ratio"], "First and redistributed load")
    passed = read_data("StationChecks")
    check(len(passed)==42 and all(a["passed"]==1 for a in passed), "Station assertions")
    drive = read_data("StationDrive")
    check([r["state"] for r in drive] == ["airborne","delivered","fell","reset"] and
          all(r["passed"] for r in drive) and drive[0]["z_cm"]>130 and drive[1]["x_cm"]>1200 and
          drive[2]["z_cm"] < -500 and drive[3]["x_cm"] == -1240, "Drive and reset")
    live = read_data("LiveRates")
    hz = [75,90,120,144,165,240]
    check(len(live)==18 and {(x["trial"],x["hz"]) for x in live} ==
          {(t,v) for t in ("run","assist","braced") for v in hz}, "High-rate trials")
    for run in live:
        lose = run["trial"]=="run"
        check(run["passed"] and run["broken"]==lose and run["at_goal"]!=lose and
              ((run["z_cm"] < -56) if lose else (run["x_cm"] > 976 and 91 < run["z_cm"] < 94)),run)
    station.update(source_archive=source["archive_sha256"], live_hz=hz, drive=drive, checks=len(passed))
    return station


def build():
    session = json.loads((DATA / "Session.json").read_text(encoding="utf-8"))
    probe, host = verify_plugins(session)
    counts = {}
    groups = ["Checks", "WalkChecks", "InputTestChecks", "TrailTestChecks", "ShotsChecks", "PerfChecks"]
    if session["media"]:
        groups += ["MovieChecks", "TrailMovieChecks"]
    for name in groups:
        rows = read_data(name)
        check(len(rows) and all(x["pass"] == 1 for x in rows), name)
        counts[name] = len(rows)
    counts["PluginCheck"] = probe["passes"]
    station = verify_station(probe)
    counts["StationChecks"] = station["checks"]
    routes = make_routes()
    tuning = make_tuning(routes)
    trials = make_trial()
    bench, frames = timings()
    metrics = {r["test"]: r["actual"] for r in read_data("Checks")}
    jitter = [metrics[p + " selection switches 240 samples"] for p in ("raw", "held")]
    report = dict(routes=routes, tuning=tuning, trials=trials, benchmark=bench, frames=frames, counts=counts,
                  session=session, jitter=jitter, station=station, rates=verify_rates(), blueprints=probe["measurements"], cooked=host, review=solver_review(routes))
    summary = {k: v for k, v in report.items() if k not in ("tuning", "trials", "routes")}
    summary["routes"] = []
    for route in routes:
        rows = route["rows"]
        info = {k: v for k, v in route.items() if k not in ("rows", "nodes", "members")}
        info.update(stations=len(rows), first_x_cm=route["x0"] + 10 * route["first"],
                    actual_timber_peak=rows[route["first"]][0], intact_timber_peak=max(r[0] for r in rows),
                    reference_peak=rows[route["peak"]][1])
        summary["routes"].append(info)
    summary["trials"] = {k: {a: b for a, b in v.items() if a != "values"} for k, v in trials.items()}
    write_json(DATA / "Summary.json", summary)
    template = (ROOT / "Tools" / "report.html").read_text(encoding="utf-8-sig")
    check(template.count("/*REPORT_DATA*/") == 1, "Report template")
    embedded = json.dumps(report, separators=(",", ":"), ensure_ascii=False, allow_nan=False).replace("<", r"\u003c")
    html = template.replace("/*REPORT_DATA*/", embedded)
    (RESULTS / "index.html").write_text(html, encoding="utf-8")
    print("Verified 32 crossings /", sum(len(r["rows"]) for r in routes), "positions / 480 variants / 856 trial frames")
    print("Passed", counts)
    print("Report bytes", (RESULTS / "index.html").stat().st_size)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--reports", type=Path, help="Reports directory created by Tools/Lab.ps1")
    p.add_argument("--plugin", type=Path, help="PluginCheck.json beside CookedHost.json from Tools/CheckPlugins.ps1 -CookHost")
    p.add_argument("--no-media", action="store_true", help="Skip both movie exports during collection")
    args = p.parse_args()
    if args.reports or args.plugin:
        if not args.reports or not args.plugin:
            p.error("Supply --reports and --plugin together or rebuild from Results/Data by omitting both.")
        collect(args.reports.resolve(), args.plugin.resolve(), not args.no_media)
        subprocess.run([sys.executable, "-B", str(ROOT / "Tools" / "check_solver.py"),
                        "--refine", "--save", str(DATA / "SolverReview.json")], check=True)
    build()


if __name__ == "__main__":
    main()
