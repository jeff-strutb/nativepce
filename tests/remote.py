#!/usr/bin/env python3
"""remote.py: the engine's check programs run on another machine, as if they ran here.

The checks (tests/scenes/scenes.py, tests/music/music.py, tests/feature/feature.py) run here, with the oracle and every
comparison; only the engine's program runs on the other machine. A wrapper stands where the check expects the program:
it sends the program's inputs over ssh, runs it there with the same arguments and settings, and brings back what it
wrote, its output and its exit code. Nothing is compared there.

A target is a JSON file:
    {"name": "win-d3d12", "ssh": ["-i", "KEY", "user@host"], "shell": "cmd" | "sh", "dir": "C:/.../nativepce/d3d12",
     "cmake": ["-DCMAKE_SYSTEM_NAME=Windows", ...]  (a fault planted in the engine: built here with these, then sent)
     or "build_there": true                         (sent as source and built there with cmake and ninja)
     "configure": ["-DNPCE_RENDER=vulkan", ...],    (the engine's own settings, both ways)
     "env": {"VK_DRIVER_FILES": "..."}}             (settings every run there is given, before the check's own)

    remote.py wrap TARGET.json EXE WRAPPER [--cwd]   writes WRAPPER, which runs dir/bin/EXE there
    remote.py run TARGET.json EXE [--cwd] -- ARGS     what a wrapper does
    remote.py stop TARGET.json                        ends whatever of this target's own is still running there

What is sent and brought back, by the programs' own options: --scene, --script and --input are sent; --sound and --log
brought back; --shots a folder brought back; PORT_RESDIR's folder sent (only what changed since it was last sent);
with --cwd (the feature check, whose saves are under its working folder) the working folder is sent before and brought
back after, exactly (what the program deleted is deleted here). Every absolute path in an argument or in a setting
passed on (RR_*, SCENE_*, NPCE_*, PORT_*) names the same place under dir/m there.
"""
import hashlib, json, os, shlex, shutil, subprocess, sys, tarfile, io, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SENT = ("--scene", "--script", "--input")
BACK = ("--sound", "--log")
BACK_DIRS = ("--shots",)
ENV_PREFIXES = ("RR_", "SCENE_", "NPCE_", "PORT_")
TIMEOUT = int(os.environ.get("NPCE_REMOTE_TIMEOUT", "900"))


def load(path):
    with open(path) as f:
        t = json.load(f)
    t["path"] = os.path.abspath(path)
    t["dir"] = t["dir"].rstrip("/")
    return t


def ssh_cmd(t):
    cm = os.path.expanduser("~/.ssh/npce-cm-%C")
    return ["ssh", "-o", "BatchMode=yes", "-o", "IdentitiesOnly=yes", "-o", "ControlMaster=auto",
            "-o", f"ControlPath={cm}", "-o", "ControlPersist=120"] + t["ssh"]


def ssh_env():
    e = dict(os.environ)
    e.pop("SSH_AUTH_SOCK", None)
    return e


def rel(p):
    """a local absolute path's place under dir/m there"""
    p = os.path.abspath(p)
    r = os.path.relpath(p, ROOT)
    return "r/" + r if not r.startswith("..") else "a" + p


def there(t, p):
    return t["dir"] + "/m/" + rel(p)


def win(p):
    return p.replace("/", "\\")


def add(tar, path, arc):
    """a file or folder into the tar, under arc (FIFOs as FIFOs; links as links)"""
    tar.add(path, arcname=arc, recursive=True)


# ---- what PORT_RESDIR's folder held when it was last sent ----

def cache_path(t):
    return os.path.join(ROOT, "build", "remote", t["name"] + "-sent.json")


def changed_files(t, d):
    try:
        with open(cache_path(t)) as f:
            sent = json.load(f)
    except (OSError, ValueError):
        sent = {}
    out = []
    for base, _, files in os.walk(d):
        for n in files:
            p = os.path.join(base, n)
            st = os.stat(p)
            if sent.get(p) != [st.st_size, st.st_mtime_ns]:
                out.append(p)
    return out, sent


def mark_sent(t, sent, files):
    for p in files:
        st = os.stat(p)
        sent[p] = [st.st_size, st.st_mtime_ns]
    os.makedirs(os.path.dirname(cache_path(t)), exist_ok=True)
    with open(cache_path(t), "w") as f:
        json.dump(sent, f)


# ---- one run ----

def run(t, exe, args, cwd_sync):
    job = f"{os.getpid()}-{time.time_ns()}"
    sent, back, back_dirs = [], [], []
    new_args = []
    i = 0
    while i < len(args):
        a = args[i]
        if a in SENT + BACK + BACK_DIRS + ("--fifo", "--after") and i + 1 < len(args):
            p = os.path.abspath(args[i + 1])
            (sent if a in SENT else back_dirs if a in BACK_DIRS else back if a in BACK else []).append(p)
            new_args += [a, there(t, p)]
            i += 2
            continue
        new_args.append(there(t, a) if os.path.isabs(a) else a)
        i += 1
    env = dict(t.get("env", {}))     # the target's own (a driver chosen for it), then what the check sets
    resdir = None
    for k, v in os.environ.items():
        if k.startswith(ENV_PREFIXES) and k != "NPCE_REMOTE":
            if os.path.isabs(v):
                if k == "PORT_RESDIR":
                    resdir = os.path.abspath(v)
                env[k] = there(t, v)
            else:
                env[k] = v
    cwd = os.getcwd() if cwd_sync else None

    # the tar sent: the inputs, the resource folder's changes, the working folder, and the job
    buf = io.BytesIO()
    res_files, res_sent = ([], None)
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.GNU_FORMAT) as tar:
        for p in sent:
            add(tar, p, rel(p))
        if resdir:
            res_files, res_sent = changed_files(t, resdir)
            for p in res_files:
                add(tar, p, rel(p))
        if cwd:
            add(tar, cwd, rel(cwd))
        script = job_script(t, exe, new_args, env, job, back, back_dirs, cwd)
        data = script.encode()
        ti = tarfile.TarInfo(f".job/{job}.{'cmd' if t['shell'] == 'cmd' else 'sh'}")
        ti.size = len(data)
        tar.addfile(ti, io.BytesIO(data))
    m = t["dir"] + "/m"
    if t["shell"] == "cmd":
        # (an `if` takes the rest of its line as its body: each is kept in brackets)
        pre = f'(if not exist "{win(m)}" mkdir "{win(m)}")'
        if cwd:
            pre += f' & (if exist "{win(there(t, cwd))}" rmdir /s /q "{win(there(t, cwd))}")'
        remote = f'{pre} & cd /d "{win(m)}" && tar -xf - && call ".job\\{job}.cmd"'
    else:
        pre = f"mkdir -p {shlex.quote(m)}"
        if cwd:
            pre += f" && rm -rf {shlex.quote(there(t, cwd))}"
        remote = f"{pre} && cd {shlex.quote(m)} && tar -xf - && sh .job/{job}.sh"
    try:
        p = subprocess.run(ssh_cmd(t) + [remote], input=buf.getvalue(), capture_output=True, timeout=TIMEOUT,
                           env=ssh_env())
    except subprocess.TimeoutExpired:
        stop(t)
        sys.stderr.write(f"remote.py: {exe} on {t['name']} ran past {TIMEOUT} s and was ended there\n")
        return 124
    if resdir and res_sent is not None and p.returncode == 0:
        mark_sent(t, res_sent, res_files)
    try:
        tar = tarfile.open(fileobj=io.BytesIO(p.stdout), mode="r:")
    except tarfile.TarError:
        sys.stderr.write(f"remote.py: nothing came back from {t['name']} (ssh exit {p.returncode}): "
                         f"{p.stderr.decode(errors='replace')[-2000:]}{p.stdout[:400]!r}\n")
        return 125
    with tar:
        names = tar.getnames()
        if cwd:
            # the working folder as it is there, exactly
            for n in os.listdir(cwd):
                q = os.path.join(cwd, n)
                if os.path.isdir(q) and not os.path.islink(q):
                    shutil.rmtree(q)
                else:
                    os.remove(q)
        out = err = b""
        rc = None
        times = {}
        for member in tar.getmembers():
            name = member.name.replace("\\", "/")
            if name.startswith("./"):
                name = name[2:]
            if name.startswith(".job/"):
                f = tar.extractfile(member)
                body = f.read() if f else b""
                if name.endswith(".out"):
                    out = body
                elif name.endswith(".err"):
                    err = body
                elif name.endswith(".rc"):
                    rc = int(body.decode().strip() or "1")
                elif name.endswith((".t0", ".t1")):
                    times[name[-2:]] = seconds_of(body.decode().strip())
                continue
            local = "/" + name[2:] if name.startswith("a/") else os.path.join(ROOT, name[2:])
            member.name = local.lstrip("/")
            # "tar": FIFOs kept (the feature check's held write), nothing outside "/"
            tar.extract(member, path="/", set_attrs=False, filter="tar")
    sys.stdout.buffer.write(out)
    sys.stdout.flush()
    sys.stderr.buffer.write(err)
    if times.get("t0") is not None and times.get("t1") is not None:
        # the program's own time there, without the transfer (a check that times a run reads this line)
        d = times["t1"] - times["t0"]
        sys.stderr.write(f"remote.py: ran {d + 86400 if d < 0 else d:.3f} s there\n")
    if rc is None:
        sys.stderr.write(f"remote.py: no exit code came back from {t['name']}: {p.stderr.decode(errors='replace')[-1000:]}\n")
        return 125
    return rc


def job_script(t, exe, args, env, job, back, back_dirs, cwd):
    m = t["dir"] + "/m"
    prog = t["dir"] + "/bin/" + exe
    # what is inside the working folder comes back with it (listed twice, tar would make the second a hard link)
    inside = (lambda p: os.path.abspath(p).startswith(cwd.rstrip("/") + "/")) if cwd else (lambda p: False)
    outs = [rel(p) for p in back if not inside(p)]
    dirs = [rel(p) for p in back_dirs if not inside(p)]
    if t["shell"] == "cmd":
        L = ["@echo off", f'cd /d "{win(m)}"']
        for o in outs:
            L.append(f'if exist "{win(o)}" del /q "{win(o)}"')
            L.append(f'if not exist "{win(os.path.dirname(o))}" mkdir "{win(os.path.dirname(o))}"')
        for d in dirs:
            L.append(f'if not exist "{win(d)}" mkdir "{win(d)}"')
            L.append(f'if exist "{win(d)}\\*.ppm" del /q "{win(d)}\\*.ppm"')
        for k, v in env.items():
            L.append(f'set "{k}={v}"')
        if cwd:
            L.append(f'cd /d "{win(there(t, cwd))}"')
        q = " ".join(cmd_quote(a) for a in args)
        L.append(f'>"{win(m)}\\.job\\{job}.t0" echo %TIME%')
        L.append(f'"{win(prog)}" {q} > "{win(m)}\\.job\\{job}.out" 2> "{win(m)}\\.job\\{job}.err"')
        L.append(f'>"{win(m)}\\.job\\{job}.rc" echo %ERRORLEVEL%')
        L.append(f'>"{win(m)}\\.job\\{job}.t1" echo %TIME%')
        L.append(f'cd /d "{win(m)}"')
        L.append(f'>".job\\{job}.list" echo .job/{job}.out')
        L.append(f'>>".job\\{job}.list" echo .job/{job}.err')
        L.append(f'>>".job\\{job}.list" echo .job/{job}.rc')
        L.append(f'>>".job\\{job}.list" echo .job/{job}.t0')
        L.append(f'>>".job\\{job}.list" echo .job/{job}.t1')
        for o in outs + dirs + ([rel(cwd)] if cwd else []):
            L.append(f'if exist "{win(o)}" >>".job\\{job}.list" echo {o}')
        L.append(f'tar -cf - -T ".job\\{job}.list"')
        L.append(f'del /q ".job\\{job}.*"')
        return "\r\n".join(L) + "\r\n"
    L = ["cd " + shlex.quote(m)]
    for o in outs:
        L.append(f"rm -f {shlex.quote(o)}; mkdir -p {shlex.quote(os.path.dirname(o))}")
    for d in dirs:
        L.append(f"mkdir -p {shlex.quote(d)}; rm -f {shlex.quote(d)}/*.ppm")
    for k, v in env.items():
        L.append(f"export {k}={shlex.quote(v)}")
    if cwd:
        L.append("cd " + shlex.quote(there(t, cwd)))
    q = " ".join(shlex.quote(a) for a in args)
    L.append(f"date +%s.%N > {shlex.quote(m)}/.job/{job}.t0")
    L.append(f"timeout -k 5 {TIMEOUT - 30} {shlex.quote(prog)} {q} > {shlex.quote(m)}/.job/{job}.out "
             f"2> {shlex.quote(m)}/.job/{job}.err")
    L.append(f"echo $? > {shlex.quote(m)}/.job/{job}.rc")
    L.append(f"date +%s.%N > {shlex.quote(m)}/.job/{job}.t1")
    L.append("cd " + shlex.quote(m))
    L.append(f"set -- .job/{job}.out .job/{job}.err .job/{job}.rc .job/{job}.t0 .job/{job}.t1")
    for o in outs + dirs + ([rel(cwd)] if cwd else []):
        L.append(f"[ -e {shlex.quote(o)} ] && set -- \"$@\" {shlex.quote(o)}")
    L.append('tar -cf - "$@"')
    L.append(f"rm -f .job/{job}.*")
    return "\n".join(L) + "\n"


def seconds_of(s):
    """seconds from `date +%s.%N`, or from cmd's %TIME% (H:MM:SS.cc, a comma in some places)"""
    import re
    m = re.match(r"\s*(\d+):(\d+):(\d+)[.,](\d+)", s)
    if m:
        h, mi, se, cs = m.groups()
        return int(h) * 3600 + int(mi) * 60 + int(se) + int(cs) / 10 ** len(cs)
    try:
        return float(s)
    except ValueError:
        return None


def ran_there(stderr):
    """the program's own time on the other machine, from a wrapper's stderr; None when it ran here"""
    for l in stderr.splitlines():
        if l.startswith("remote.py: ran ") and l.endswith(" s there"):
            return float(l.split()[2])
    return None


def cmd_quote(a):
    return f'"{a}"' if (" " in a or not a) else a


def stop(t):
    """ends every process there whose program is under this target's folder (only this target's own)"""
    if t["shell"] == "cmd":
        ps = (f"Get-Process | Where-Object {{ $_.Path -like '{win(t['dir'])}\\*' }} | "
              "ForEach-Object { $_.Id; Stop-Process -Id $_.Id -Force }")
        cmd = ["powershell", "-NoProfile", "-Command", f'"{ps}"']
        r = subprocess.run(ssh_cmd(t) + [" ".join(cmd)], capture_output=True, text=True, env=ssh_env(), timeout=60)
    else:
        r = subprocess.run(ssh_cmd(t) + [f"pkill -KILL -e -f '^{t['dir']}/' || true"], capture_output=True, text=True,
                           env=ssh_env(), timeout=60)
    return r.stdout


# ---- every core there kept busy (the feature check's loaded machine) ----

HOG = """#include <time.h>
int main(int argc, char **argv) { time_t end = time(0) + (argc > 1 ? atoi(argv[1]) : 300); volatile unsigned long x = 0;
    for (;;) if (!(++x & 0xFFFFFF) && time(0) > end) return 0; }
"""


class Busy:
    """one busy process a core there, each its own program under this target's folder (bin/hog), ending itself after
    300 s at most; stop() ends them (stop(t): only this target's own)"""
    def __init__(self, t):
        self.t = t
        make_hog(t, os.path.join(ROOT, "build", "remote"))
        if t["shell"] == "cmd":
            n = subprocess.run(ssh_cmd(t) + ["echo %NUMBER_OF_PROCESSORS%"], capture_output=True, text=True,
                               env=ssh_env(), timeout=60).stdout.strip()
            hog = win(t["dir"] + "/bin/hog.exe")
            # (the loop in brackets: cmd takes the rest of the line into a for's body)
            cmd = f'(for /l %i in (2,1,{n}) do @start "" /b "{hog}" 300) & "{hog}" 300'
        else:
            n = subprocess.run(ssh_cmd(t) + ["nproc"], capture_output=True, text=True, env=ssh_env(),
                               timeout=60).stdout.strip()
            hog = t["dir"] + "/bin/hog"
            cmd = f'for i in $(seq {n}); do {hog} 300 & done; wait'
        self.n = int(n)
        self.p = subprocess.Popen(ssh_cmd(t) + [cmd], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                  env=ssh_env())
        time.sleep(1.0)

    def stop(self):
        self.p.kill()
        self.p.wait()
        stop(self.t)


def make_hog(t, base):
    """bin/hog there, from HOG"""
    src = os.path.join(base, "hog.c")
    with open(src, "w") as f:
        f.write("#include <stdlib.h>\n" + HOG)
    if t["shell"] == "cmd":
        exe = os.path.join(base, "hog.exe")
        subprocess.run(["x86_64-w64-mingw32-gcc", "-O1", "-static", src, "-o", exe], check=True)
        send(t, exe)
    else:
        with open(src, "rb") as f:
            subprocess.run(ssh_cmd(t) + [f"mkdir -p {t['dir']}/bin && cc -O1 -x c - -o {t['dir']}/bin/hog"],
                           input=f.read(), check=True, env=ssh_env(), timeout=120)


# ---- a fault planted in the engine: built for the target ----

def build(t, tree, base, target):
    """the check program `target` built from the source tree `tree` for the target; a wrapper's path (here)"""
    name = hashlib.sha1(os.path.abspath(tree).encode()).hexdigest()[:10]
    exe = f"plant-{name}/{target}" + (".exe" if t["shell"] == "cmd" else "")
    if t.get("build_there"):
        rt = t["dir"] + "/src/" + name
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w", format=tarfile.GNU_FORMAT) as tar:
            tar.add(tree, arcname="tree")
        cfg = " ".join(shlex.quote(c) for c in t.get("configure", []))
        cmd = (f"rm -rf {rt} && mkdir -p {rt} && cd {rt} && tar -xf - && "
               f"cmake -S tree -B b -G Ninja -DCMAKE_BUILD_TYPE=Debug -DNPCE_TESTS=ON {cfg} > cfg.log 2>&1 && "
               f"cmake --build b --target {target} > build.log 2>&1 && mkdir -p {t['dir']}/bin/plant-{name} && "
               f"cp b/tests/{target} {t['dir']}/bin/plant-{name}/ && rm -rf {rt} || "
               f"{{ tail -40 cfg.log build.log; exit 1; }}")
        r = subprocess.run(ssh_cmd(t) + [cmd], input=buf.getvalue(), capture_output=True, env=ssh_env(), timeout=1200)
        if r.returncode:
            raise RuntimeError(f"remote build of {target} failed: {r.stdout.decode()[-2000:]}{r.stderr.decode()[-1000:]}")
    else:
        b = os.path.join(base, "build-" + t["name"])
        for cmd in (["cmake", "-S", tree, "-B", b, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug", "-DNPCE_TESTS=ON"]
                    + t.get("cmake", []) + t.get("configure", []),
                    ["cmake", "--build", b, "--target", target]):
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
            if r.returncode:
                raise RuntimeError(f"{' '.join(cmd)}: {r.stdout[-1500:]}{r.stderr[-1500:]}")
        send(t, os.path.join(b, "tests", target + ".exe"), f"plant-{name}")
    w = os.path.join(base, f"remote-{t['name']}-{target}")
    wrap(t, exe, w, cwd=(target == "feature"))
    return w


def send(t, local, sub=""):
    """a local file into dir/bin/sub there"""
    d = t["dir"] + "/bin" + ("/" + sub if sub else "")
    mk = f'(if not exist "{win(d)}" mkdir "{win(d)}")' if t["shell"] == "cmd" else f"mkdir -p {shlex.quote(d)}"
    subprocess.run(ssh_cmd(t) + [mk], check=True, capture_output=True, env=ssh_env(), timeout=60)
    host = t["ssh"][-1]
    opts = [o for o in t["ssh"][:-1]]
    subprocess.run(["scp", "-q", "-o", "BatchMode=yes", "-o", "IdentitiesOnly=yes"] + opts + [local, f"{host}:{d}/"],
                   check=True, env=ssh_env(), timeout=300)


def wrap(t, exe, wrapper, cwd=False):
    os.makedirs(os.path.dirname(os.path.abspath(wrapper)), exist_ok=True)
    with open(wrapper, "w") as f:
        f.write("#!/bin/sh\nexec %s %s run %s %s%s -- \"$@\"\n" % (
            shlex.quote(sys.executable), shlex.quote(os.path.abspath(__file__)), shlex.quote(t["path"]),
            shlex.quote(exe), " --cwd" if cwd else ""))
    os.chmod(wrapper, 0o755)


def target_of_env():
    p = os.environ.get("NPCE_REMOTE")
    return load(p) if p else None


def main():
    a = sys.argv[1:]
    if len(a) >= 4 and a[0] == "wrap":
        wrap(load(a[1]), a[2], a[3], cwd="--cwd" in a[4:])
        return 0
    if len(a) >= 3 and a[0] == "run" and "--" in a:
        k = a.index("--")
        rc = run(load(a[1]), a[2], a[k + 1:], "--cwd" in a[3:k])
        return rc % 256 or (1 if rc else 0)
    if len(a) == 2 and a[0] == "stop":
        print(stop(load(a[1])))
        return 0
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main())
