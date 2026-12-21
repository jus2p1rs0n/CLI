"""全螢幕畫面（/story、/set、/pet、/focus、-c 配色…）的共用裝飾器：進去前先讓常駐小寵物暫停，離開後再回來。"""
from __future__ import annotations
import functools


def fullscreen(fn):
    @functools.wraps(fn)
    def wrapper(*a, **kw):
        from . import pet_strip
        pet_strip.pause()
        try:
            return fn(*a, **kw)
        finally:
            pet_strip.resume()
    return wrapper


__all__ = ["fullscreen"]
