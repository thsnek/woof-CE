"""Exercise release media in QEMU. The installer only sees a new disposable disk."""
import argparse
import csv
import io
import json
import os
from pathlib import Path
import socket
import shutil
import subprocess
import tempfile
import time
from contextlib import contextmanager

from PIL import Image, ImageOps


def ocr(image):
    gray = ImageOps.invert(image.convert("L"))
    data = io.BytesIO()
    gray.resize((gray.width * 2, gray.height * 2)).save(data, "PNG")
    result = subprocess.run(["tesseract", "stdin", "stdout", "--psm", "11", "tsv"],
                            input=data.getvalue(), stdout=subprocess.PIPE, check=True,
                            env=dict(os.environ, OMP_THREAD_LIMIT="1"))
    return [w for w in csv.DictReader(io.StringIO(result.stdout.decode()), delimiter="\t")
            if w["text"].strip()]


def button(image, danger=False):
    # Identify a wide, flat fill with rounded corners, excluding the shelf.
    pixels = image.convert("RGB").load()
    hits = []
    for y in range(20, image.height - 46, 2):
        start = 0
        for x in range(1, image.width):
            if pixels[x,y] != pixels[start,y]:
                if 60 < x-start < 330:
                    r,g,b = pixels[start,y]
                    lightness = (max(r, g, b) + min(r, g, b)) / 2
                    is_primary = min(r, g, b) > 95 and 143 < lightness < 200
                    if (danger and (r,g,b) == (84,37,35)) or (not danger and is_primary):
                        hits.append(((start+x)//2, y, x-start, pixels[start,y]))
                start = x
    for x,y,width,color in reversed(hits):
        if y > 24 and sum(pixels[x-width//2+6,y-i] == color for i in range(22)) >= 16:
            return x,y-15
    raise ValueError("Could not locate the action button")


class Monitor:
    def __init__(self, sock, dest):
        self.stream = sock.makefile("rwb", buffering=0)
        self.dest = dest
        self.events = set()
        self.read()
        self.execute("qmp_capabilities")

    def read(self):
        return json.loads(self.stream.readline())

    def execute(self, command, **args):
        self.stream.write(json.dumps(dict(execute=command, arguments=args)).encode()+b"\n")
        while True:
            response = self.read()
            if "event" in response:
                self.events.add(response["event"])
            if "error" in response:
                raise RuntimeError(response)
            if "return" in response:
                return response["return"]

    def wait(self, stage, phrase, seconds=180):
        end = time.monotonic() + seconds
        path = self.dest / (stage+".ppm")
        while time.monotonic() < end:
            time.sleep(4)
            self.execute("screendump", filename=str(path))
            with Image.open(path) as shot:
                self.image = shot.convert("RGB")
            path.unlink()
            self.image.save(path.with_suffix(".png"))
            self.words = ocr(self.image)
            text = " ".join(w["text"] for w in self.words).lower()
            print(stage, self.image.size, self.image.getextrema(), text[:450], flush=True)
            if phrase == "first-time setup":
                if ("setup" in text and "step 1 of 9" in text and
                        "temporary session" not in text):
                    return
            elif phrase in text:
                return
        raise TimeoutError(f"{stage} did not show {phrase!r}")

    def key(self, name):
        self.execute("send-key", keys=[{"type":"qcode", "data":name}])
        time.sleep(.35)

    def click(self, x, y):
        print("Click at", x, y, "on", self.image.size, flush=True)
        self.execute("input-send-event", events=[
            {"type":"abs","data":{"axis":axis,"value":round(pos*32767/size)}}
            for axis,pos,size in zip("xy",(x,y),self.image.size)])
        time.sleep(.3)
        for down in (True,False):
            self.execute("input-send-event", events=[{"type":"btn","data":{"button":"left","down":down}}])
            time.sleep(.15)


@contextmanager
def boot(disk, dest, iso=None, firmware=None):
    with tempfile.TemporaryDirectory() as temp:
        address = str(Path(temp)/"qmp")
        args = ["qemu-system-x86_64", "-accel", "kvm" if os.access("/dev/kvm",os.W_OK) else "tcg",
                "-cpu","host" if os.access("/dev/kvm",os.W_OK) else "max","-m","2048","-smp","2","-display","none","-nic","none",
                "-usb","-device","usb-tablet","-qmp",f"unix:{address},server=on,wait=off",
                "-drive",f"file={disk},format=qcow2,if=ide","-serial",f"file:{dest}/{disk.stem}-{'live' if iso else 'disk'}.log"]
        if iso:
            args.extend(["-cdrom",str(iso),"-boot","d"])
        else:
            serial = str(Path(temp)/"serial")
            log = dest/(disk.stem+"-disk.log")
            args[-2:] = ["-chardev", f"socket,id=console,path={serial},server=on,wait=off,logfile={log}",
                         "-serial", "chardev:console"]
        if firmware:
            variables = Path(temp)/"vars.fd"
            shutil.copyfile(firmware.replace("_CODE_", "_VARS_"), variables)
            args.extend(["-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={firmware}",
                         "-drive",f"if=pflash,unit=1,format=raw,file={variables}", "-snapshot"])
        print("Starting", args, flush=True)
        with subprocess.Popen(args) as proc, socket.socket(socket.AF_UNIX) as sock:
            try:
                sock.settimeout(30)
                for _ in range(100):
                    if proc.poll() is not None:
                        raise RuntimeError("VM exited before QMP startup")
                    try:
                        sock.connect(address)
                        break
                    except (FileNotFoundError, ConnectionRefusedError):
                        time.sleep(.1)
                monitor = Monitor(sock, dest)
                monitor.serial = str(Path(temp)/"serial")
                monitor.process = proc
                yield monitor
            finally:
                proc.terminate()
                proc.wait(timeout=20)


def power_check(vm):
    for action in ("restart", "shut"):
        with socket.socket(socket.AF_UNIX) as tty:
            tty.settimeout(10)
            tty.connect(vm.serial)
            tty.sendall(b"\r")
            time.sleep(1)
            tty.sendall(b"export HOME=/root PATH=/usr/sbin:/usr/bin:/sbin:/bin DISPLAY=:0; "
                        b"cat /proc/sys/kernel/random/boot_id /etc/rc.d/PUPSTATE; "
                        b"mkdir -p /root/.config/velqi; cd /root/.config/velqi; "
                        b"cat theme.conf; echo READY_FOR_POWER\r")
            output = b""
            while b"\nREADY_FOR_POWER" not in output:
                chunk = tty.recv(8192)
                if not chunk:
                    raise RuntimeError("Lost serial console")
                output += chunk
            print(output.decode(errors="replace"), flush=True)
            if action == "restart":
                tty.sendall(b"printf '[General]\\nfont_scale=1.05\\n' >theme.conf; sync\r")
                time.sleep(2)
            else:
                persisted = b"font_scale=1.05" in output
            time.sleep(4)
            tty.sendall(b"velqi-notify --power-menu\r")
            vm.wait("menu-"+action, "restart", 25)
            word = next(w for w in vm.words if w["text"].lower() == action)
            vm.click(int(word["left"])//2+10, int(word["top"])//2+5)
        if action == "restart":
            vm.wait("restarting", "", 15)
            for _ in range(60):
                vm.execute("query-status")
                if "RESET" in vm.events:
                    break
                time.sleep(1)
            vm.wait("restarted", "first-time setup")
            if "RESET" not in vm.events:
                raise RuntimeError("No guest reset observed")
        else:
            vm.process.wait(timeout=60)
            if vm.process.returncode:
                raise RuntimeError("QEMU exited abnormally")
            print("Guest shut down. Theme preference persisted:", persisted)
            if not persisted:
                raise RuntimeError("Preference lost on restart")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("iso", type=Path)
    parser.add_argument("qcow2", type=Path)
    parser.add_argument("--output", type=Path, default=Path("boot-results"))
    opts = parser.parse_args()
    dest = opts.output.resolve()
    dest.mkdir(parents=True, exist_ok=True)
    subprocess.run(["qemu-img","check",opts.qcow2],check=True)
    with tempfile.TemporaryDirectory() as temp:
        disk = Path(temp)/"blank.qcow2"
        subprocess.run(["qemu-img","create","-f","qcow2",disk,"8G"],check=True)
        with boot(disk,dest,iso=opts.iso) as vm:
            vm.wait("welcome-try","temporary session")
            time.sleep(2)
            vm.key("spc")
            vm.wait("try-desktop","")
            if any("temporary" in w["text"].lower() for w in vm.words):
                raise RuntimeError("Try did not dismiss welcome")
            vm.click(80, 90)
            vm.wait("shortcut-installer","system memory",30)
        with boot(disk,dest,iso=opts.iso) as vm:
            vm.wait("live","temporary session")
            # Avoid sending Tab while Openbox is still transferring focus.
            # Selecting Try here would dismiss the window and skip installation.
            time.sleep(2)
            vm.click(*button(vm.image))
            try:
                vm.wait("installer","system memory",20)
            except TimeoutError:
                if not any("temporary" in w["text"].lower() for w in vm.words):
                    raise
                vm.key("tab")
                vm.key("spc")
                vm.wait("installer","system memory",30)
            # Continue stays in the same footer on both pages. Hover and
            # keyboard focus change the fill and its visible width.
            next_position = button(vm.image)
            vm.click(*next_position)
            vm.wait("guided","guided",30)
            vm.click(*next_position)
            vm.wait("review","understand",30)
            word = next(w for w in vm.words if "understand" in w["text"].lower())
            vm.click(int(word["left"])//2+10, int(word["top"])//2+5)
            vm.click(*next_position)
            vm.wait("confirm","confirm disk write",30)
            vm.click(*button(vm.image,danger=True))
            vm.wait("installed","installed successfully",360)
        subprocess.run(["qemu-img","check",disk],check=True)
        with boot(disk,dest) as vm:
            vm.wait("disk-only","first-time setup")
            power_check(vm)
    try:
        with boot(opts.qcow2,dest,firmware="/usr/share/OVMF/OVMF_CODE_4M.fd") as vm:
            try:
                vm.wait("uefi","first-time setup",55)
            finally:
                # Read diagnostics from the disposable VM's local serial console.
                with socket.socket(socket.AF_UNIX) as tty:
                    tty.settimeout(10)
                    tty.connect(vm.serial)
                    tty.sendall(b"\r")
                    time.sleep(1)
                    tty.sendall(b"export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root DISPLAY=:0; "
                                b"cat /proc/fb /sys/class/graphics/fb0/virtual_size; "
                                b"ls /dev/dri /dev/fb*; tail -40 /tmp/xerrs.log; "
                                b"tail -80 /var/log/Xorg.0.log; xrandr --query; locale -a; "
                                b"velqi-pkg list-json | jq -r '.[] | select(.category==\"Games\") | [.name,.installed_version] | @tsv'; "
                                b"echo CHECKS_DONE\r")
                    output = b""
                    while b"\nCHECKS_DONE" not in output:
                        chunk = tty.recv(8192)
                        if not chunk:
                            break
                        output += chunk
                    print(output.decode(errors="replace"))
    finally:
        print("Firmware serial tail:", (dest/(opts.qcow2.stem+"-disk.log")).read_bytes()[-1200:])


if __name__ == "__main__":
    main()
