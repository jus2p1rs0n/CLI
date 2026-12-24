"""Shared standard-library imports for the cool application package."""
from __future__ import annotations

import base64
import getpass
import hashlib
import importlib.util
import json
import os
import re
import secrets
import shutil
import ssl
import subprocess
import sys
import tempfile
import time
import urllib.request
from datetime import datetime
from pathlib import Path

# getpass 在 Windows 上一律直接讀主控台，stdin 是管線（例如桌面程式、腳本）時會永遠卡住；
# 非互動 stdin 時改為從 stdin 讀一行。互動終端機行為不變（仍隱藏輸入）。
_orig_getpass = getpass.getpass

def _stdin_aware_getpass(prompt="Password: ", stream=None):
    if sys.stdin is not None and not sys.stdin.isatty():
        sys.stdout.write(prompt)
        sys.stdout.flush()
        line = sys.stdin.readline()
        if not line:
            raise EOFError
        return line.rstrip("\r\n")
    return _orig_getpass(prompt, stream)

getpass.getpass = _stdin_aware_getpass

# 新電腦常見錯誤 CERTIFICATE_VERIFY_FAILED：Python 只認 Windows 憑證庫裡「已經下載過」的根憑證，
# 而 Windows 是用到才下載（瀏覽器登入不會觸發），所以 cool -l 成功、cool -t 卻連不上。
# 這裡在照常驗證的前提下，額外信任 coolenglish 所用的 TWCA 根憑證；urllib 的 HTTPS 連線都走這裡。
#
# 另一種 CERTIFICATE_VERIFY_FAILED 是「Missing Subject Key Identifier」：Python 3.13 起預設多開 VERIFY_X509_STRICT，
# 而 coolenglish 的憑證少了這個欄位。只關掉這項格式檢查（等於 Python 3.12 的預設）；
# 簽發者、網域、有效期限仍然照常驗證，不要改成 CERT_NONE。
_EXTRA_CA = Path(__file__).resolve().parent / "certs" / "twca.pem"


def _https_context(*args, **kwargs):
    context = ssl.create_default_context(*args, **kwargs)
    context.verify_flags &= ~ssl.VERIFY_X509_STRICT
    try:
        text = _EXTRA_CA.read_text(encoding="utf-8")        # 用內容而不是路徑載入，中文資料夾也沒問題
        for block in text.split("-----BEGIN CERTIFICATE-----")[1:]:
            context.load_verify_locations(cadata="-----BEGIN CERTIFICATE-----" + block.split("-----END CERTIFICATE-----")[0]
                                          + "-----END CERTIFICATE-----\n")
    except (OSError, ValueError, ssl.SSLError):
        pass
    return context


ssl._create_default_https_context = _https_context

__all__ = [name for name in globals() if not name.startswith("__")]
