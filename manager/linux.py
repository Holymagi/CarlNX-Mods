"""What only Linux needs: the desktop's own file window, the mouse wheel, certificates, and other programs started from a packed one"""
import os
import shutil
import ssl
import subprocess
import sys

CERTIFICATES = ("/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem")


def find_certificates():
    """A packed program looks for them where the system that it was built on has them"""
    known = ssl.get_default_verify_paths()
    if sys.platform.startswith("linux") and not known.cafile and not known.capath:
        found = next((one for one in CERTIFICATES if os.path.isfile(one)), None)
        if found:
            os.environ["SSL_CERT_FILE"] = found


def outside():
    """The environment for another program: PyInstaller puts this one's own libraries first, which others can't use"""
    environment = dict(os.environ)
    if getattr(sys, "frozen", False) and os.name != "nt":
        before = environment.pop("LD_LIBRARY_PATH_ORIG", None)
        environment.pop("LD_LIBRARY_PATH", None)
        if before:
            environment["LD_LIBRARY_PATH"] = before
    return environment


def cards():
    """Where the desktop puts SD cards"""
    user = os.environ.get("USER", "")
    return next((one for one in ("/run/media/" + user, "/media/" + user) if user and os.path.isdir(one) and os.listdir(one)), None)


def chooser():
    """The program that shows the desktop's file window, or None: then Tk's has to do"""
    if not sys.platform.startswith("linux"):
        return None
    names = ["kdialog", "zenity"] if "KDE" in os.environ.get("XDG_CURRENT_DESKTOP", "").upper() else ["zenity", "kdialog"]
    return next(filter(None, map(shutil.which, names)), None)


def chooser_command(program, title, start, kinds=None):
    """`kinds`: (name, extensions) for a file, None for a folder"""
    start = os.path.join(start if start and os.path.isdir(start) else os.path.expanduser("~"), "")
    patterns = " ".join("*%s *%s" % (one, one.upper()) for one in kinds[1]) if kinds else ""
    if os.path.basename(program) == "kdialog":
        return [program, "--title", title] + (["--getopenfilename", start, "%s (%s)" % (kinds[0], patterns)] if kinds else ["--getexistingdirectory", start])
    return [program, "--file-selection", "--title=" + title, "--filename=" + start] + (["--file-filter=%s | %s" % (kinds[0], patterns)] if kinds else ["--directory"])


def choose(command):
    """What the player chose, or "" """
    run = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=outside())
    if run.returncode not in (0, 1):  # 1: cancelled
        raise OSError(run.stderr.decode(errors="replace").strip() or command[0])
    return os.fsdecode(run.stdout).rstrip("\n") if not run.returncode else ""


def wheel(window):
    """X11's wheel is two buttons for Tk before 8.7, and customtkinter's lists only know the wheel"""
    if window.tk.call("tk", "windowingsystem") == "x11" and float(window.tk.call("set", "tk_version")) < 8.7:
        for button, delta in ((4, 1), (5, -1)):
            window.bind_all("<Button-%d>" % button, lambda event, delta=delta: window.tk.call(
                "event", "generate", str(event.widget), "<MouseWheel>", "-delta", delta), add="+")
