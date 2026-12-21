"""CLI environment checks and process entry point."""
from __future__ import annotations
from ._compat import *
from .paths import *
from .colors import *
from .security import *
from .accounts import *
from .colorpicker import *
from .help import *
from .version import *
from .repl import *
from .dispatch import dispatch, help_key_for, HELP_FLAGS
from .modifiers import MODIFIERS
from . import settings as _settings
from .commands.account import *
from .commands.time_report import *
from .commands.urls import *
import ast

OPTIONAL_STDLIB_MODULES = set()
PACKAGE_DESCRIPTIONS = {
    "playwright": "登入、瀏覽課程網址及取得學習時間需要它；缺少時這些功能無法使用。",
}
DEBUG_MODE = (
    os.environ.get("COOL_DEBUG", "").lower() in ("1", "true", "yes", "on")
    or "--debug" in sys.argv[1:]
    or "-D" in sys.argv[1:]
)
if DEBUG_MODE:
    sys.argv = [sys.argv[0], *(
        arg for arg in sys.argv[1:] if arg not in ("--debug", "-D")
    )]


def _discovered_imports() -> list[tuple[str, str, str]]:
    """Discover every imported module and classify it without a dependency list."""
    modules: set[tuple[str, str]] = set()
    source_files = [
        *PROJECT_DIR.glob("*.py"),
        *PROJECT_DIR.glob("commands/**/*.py"),
        *PROJECT_DIR.glob("cool_app/**/*.py"),
    ]
    stdlib = getattr(sys, "stdlib_module_names", set())
    for source_file in source_files:
        if not source_file.is_file():
            continue
        try:
            tree = ast.parse(source_file.read_text(encoding="utf-8"))
        except (OSError, SyntaxError):
            continue
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                for alias in node.names:
                    modules.add((alias.name, alias.name.split(".", 1)[0]))
            elif isinstance(node, ast.ImportFrom):
                if node.level:
                    relative_parts = source_file.relative_to(PROJECT_DIR).with_suffix("").parts
                    package_parts = relative_parts[:-1]
                    if node.level > 1:
                        package_parts = package_parts[:-(node.level - 1)]
                    module_parts = package_parts + tuple((node.module or "").split("."))
                    display_name = ".".join(module_parts)
                    modules.add((display_name, display_name.split(".", 1)[0]))
                elif node.module and node.module != "__future__":
                    modules.add((node.module, node.module.split(".", 1)[0]))

    discovered = []
    local_modules = {
        source_file.stem for source_file in PROJECT_DIR.glob("*.py")
    } | {"commands", "cool_app"}
    for display_name, import_name in sorted(modules):
        if not display_name.strip(".") or not import_name.strip("."):
            continue
        top_level = import_name.split(".", 1)[0]
        if os.name == "nt" and top_level == "curses":
            continue
        if top_level in local_modules:
            kind = "本地模組"
        elif top_level in stdlib:
            kind = "標準庫"
        elif top_level == "cool_app":
            kind = "本地模組"
        else:
            kind = "第三方套件"
        discovered.append((display_name, import_name, kind))
    return discovered

def _debug(message: str):
    if DEBUG_MODE:
        note("DEBUG", message)

def _describe_missing(module: str) -> str:
    package = module.split(".", 1)[0]
    return PACKAGE_DESCRIPTIONS.get(
        package,
        f"需要使用 {module} 相關功能；缺少時使用該功能會失敗。",
    )

def _module_available(module: str, kind: str) -> tuple[bool, str]:
    """Check both module discovery and actual import, especially curses on Windows."""
    try:
        if importlib.util.find_spec(module) is None:
            return False, f"找不到模組 {module}"
        if kind == "第三方套件" or module == "curses":
            __import__(module)
        return True, ""
    except Exception as exc:
        return False, f"{type(exc).__name__}: {exc}"

def _ask_install(package: str, install_all: bool) -> tuple[bool, bool]:
    """Ask whether to install one package; return (install, install_all)."""
    if install_all:
        return True, True
    prompt = (
        f"\n找不到套件「{package}」。是否現在安裝？"
        " [y/n/a] (yes/no/all): "
    )
    try:
        answer = input(prompt).strip().lower()
    except (EOFError, KeyboardInterrupt):
        print()
        answer = "n"
    if answer in ("a", "all"):
        return True, True
    if answer in ("y", "yes"):
        return True, False
    return False, False

def _install_packages(packages: list[str]) -> list[str]:
    """Interactively install missing packages and return packages declined/failed."""
    declined = []
    install_all = False
    for module_name in packages:
        package = module_name
        should_install, install_all = _ask_install(package, install_all)
        if not should_install:
            declined.append(package)
            note("WARN", f"未安裝 {package}：{_describe_missing(package)}")
            continue

        status_line(f"安裝 Python 套件 {package}", "WORK")
        command = [sys.executable, "-m", "pip", "install", package]
        result = subprocess.run(command, capture_output=True, text=True)
        if (
            result.returncode != 0
            and os.name == "nt"
            and any(word in (result.stderr or "").lower() for word in ("access is denied", "permission", "拒絕"))
        ):
            _debug(f"{package} 一般安裝被拒絕，改用目前使用者安裝")
            result = subprocess.run(
                [sys.executable, "-m", "pip", "install", "--user", package],
                capture_output=True,
                text=True,
            )
        if result.returncode != 0:
            status_line(f"安裝 Python 套件 {package}", "FAILED")
            declined.append(package)
            detail = (result.stderr or result.stdout or "pip 沒有提供錯誤訊息").strip()
            note("ERR", f"{package} 安裝失敗：{detail}")
            _debug(f"pip command: {' '.join(command)}")
            continue
        status_line(f"安裝 Python 套件 {package}", "DONE")

    return declined

def ensure_python_dependencies():
    """Check imports, explain failures, and ask before installing packages."""
    dependencies = _discovered_imports()
    if not _command_requires_browser():
        dependencies = [item for item in dependencies if item[1] != "playwright"]
    missing_third_party = []
    missing_required = []
    for display_name, import_name, kind in dependencies:
        available, reason = _module_available(import_name, kind)
        if not available:
            _debug(f"檢查 {display_name} 失敗：{reason}")
        shown_name = display_name
        if available:
            status_line(f"{kind} {shown_name}", "OK")
        elif import_name in OPTIONAL_STDLIB_MODULES:
            status_line(f"{kind} {shown_name}", "SKIP")
        elif kind == "第三方套件":
            package = import_name.split(".", 1)[0]
            status_line(f"{kind} {package}", "DEPEND")
            missing_third_party.append(import_name.split(".", 1)[0])
        else:
            status_line(f"{kind} {display_name}", "FAILED")
            missing_required.append(display_name)
            _debug(f"必要模組不存在：{display_name} ({import_name})")

    missing_third_party = sorted(set(missing_third_party))
    if missing_required:
        note("ERR", f"缺少必要模組：{', '.join(missing_required)}")
        note("INFO", "這些模組屬於 Python 或本地程式的一部分，無法透過 pip 安全補救。")
        sys.exit(1)
    if not missing_third_party:
        return

    failed = _install_packages(missing_third_party)
    if failed:
        note("ERR", f"未完成的套件：{', '.join(failed)}")
        note("INFO", "程式將停止，因為缺少套件會導致登入、瀏覽器或互動功能無法正常運作。")
        sys.exit(1)

    for module_name in missing_third_party:
        package = module_name
        available, reason = _module_available(module_name, "第三方套件")
        if not available:
            status_line(f"重新檢查套件 {package}", "FAILED")
            note("ERR", f"{package} 安裝後仍無法載入：{reason}")
            sys.exit(1)
        status_line(f"重新檢查套件 {package}", "OK")

def ensure_chromium_installed():
    from .playwright_log import installed_browser_channel
    channel = installed_browser_channel()
    if channel:
        status_line("檢查瀏覽器（" + ("Microsoft Edge" if channel == "msedge" else "Google Chrome") + "）", "OK")
        return
    probe = subprocess.run(
        [sys.executable, "-m", "playwright", "install", "--dry-run", "chromium"],
        capture_output=True, text=True,
    )
    if probe.returncode == 0:
        match = re.search(
            r"Chrome for Testing .*?\n\s+Install location:\s+(.+)",
            probe.stdout,
        )
        if match:
            install_dir = Path(match.group(1).strip())
            candidates = (
                install_dir / "chrome-win" / "chrome.exe",
                install_dir / "chrome-win64" / "chrome.exe",
                install_dir / "chrome-linux64" / "chrome",
                install_dir / "chrome-linux" / "chrome",
                install_dir / "chrome",
            )
            if any(path.is_file() and os.access(path, os.X_OK) for path in candidates):
                status_line("檢查 Chromium 瀏覽器", "OK")
                return

    note("WARN", "找不到 Playwright Chromium。")
    note("INFO", "不安裝時，登入、網址瀏覽及學習時間功能會無法啟動瀏覽器。")
    should_install, _ = _ask_install("Playwright Chromium", False)
    if not should_install:
        sys.exit(1)

    status_line("下載 Chromium 瀏覽器", "WORK")
    result = subprocess.run(
        [sys.executable, "-m", "playwright", "install", "chromium"],
        capture_output=True, text=True,
    )
    if result.returncode != 0:
        status_line("下載 Chromium 瀏覽器", "FAILED")
        note("ERR", "請手動執行： playwright install chromium")
        print(result.stderr)
        sys.exit(1)
    status_line("下載 Chromium 瀏覽器", "DONE")

def _command_requires_browser() -> bool:
    """只有真的會啟動瀏覽器的指令（-l / -g，或進入互動 cool> 提示）才需要檢查瀏覽器。"""
    args = [a for a in sys.argv[1:] if a not in ("--debug", "-D")]
    if args and args[0].lower() == "sudo":
        args = args[1:]
        if args and args[0].lower() == "cool":
            args = args[1:]
    if not args:
        return True
    return args[0] in ("-l", "--login", "-g", "--go")

def main():
    if any(a in ("-v", "--version") for a in sys.argv[1:]):
        print(VERSION)
        sys.exit(0)

    if any(a in HELP_FLAGS for a in sys.argv[1:]):
        key = help_key_for([a for a in sys.argv[1:] if a not in HELP_FLAGS])
        print(CMD_HELP[key] if key in CMD_HELP else HELP_TEXT)
        sys.exit(0)

    if len(sys.argv) > 1 and sys.argv[1].lower() == "sudo":
        privileged_args = sys.argv[2:]
        if privileged_args and privileged_args[0].lower() == "cool":
            privileged_args = privileged_args[1:]
        if not privileged_args:
            note("WARN", "sudo 需搭配一個指令，例如 sudo cool -l。")
            sys.exit(2)
        if not has_sudo():
            sys.exit(1)
        sys.argv = [sys.argv[0], *privileged_args]

    if _settings.get("ui.apply_colors"):
        apply_terminal_colors()

    if len(sys.argv) == 2 and sys.argv[1] in ("/exit", "/quit", "-e", "--exit"):
        sys.exit(0)
    if len(sys.argv) == 2 and sys.argv[1] in ("-s", "--show"):
        note("WARN", "-s 已改為 /show，例如：cool -l /show、cool -g > /show")
        sys.exit(2)
    if len(sys.argv) >= 2 and sys.argv[1].lstrip("/").lower() in MODIFIERS and sys.argv[1].startswith("/"):
        note("WARN", f"{sys.argv[1]} 是附加設定，要接在指令後面，例如：cool -g > /timer 1:30:00、cool -l > /show")
        sys.exit(2)

    # Color configuration is local and does not need the browser environment.
    if len(sys.argv) > 1:
        raw1 = sys.argv[1]
        if raw1 == "-c" or raw1.lower() in ("--color", "--colour", "--colors"):
            ok = dispatch(None, [x for x in sys.argv[1:] if x not in ("--debug", "-D")])
            sys.exit(0 if ok else 1)

    status_line("環境檢查", "WORK")
    if DEBUG_MODE:
        _debug(f"Python：{sys.version.split()[0]}")
        _debug(f"執行檔：{sys.executable}")
        _debug(f"作業系統：{sys.platform} ({os.name})")
        _debug(f"工作目錄：{Path.cwd()}")
        _debug(f"專案目錄：{PROJECT_DIR}")
    ensure_python_dependencies()
    if _command_requires_browser():
        ensure_chromium_installed()
    status_line("環境檢查", "OK")
    print()

    mgr = AccountManager()

    if len(sys.argv) > 1:
        words = [x for x in sys.argv[1:] if x not in ("--debug", "-D")]
        ok = dispatch(mgr, words)
        sys.exit(0 if ok else 1)

    repl(mgr)

__all__ = [name for name in globals() if not name.startswith("__")]
