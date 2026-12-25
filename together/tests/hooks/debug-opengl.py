#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Lets the game draw with OpenGL where only a simulated graphics card is there (llvmpipe), which it refuses otherwise because that is slow. So the way that every real computer takes can be tried on a machine without a card:
start it with -v sdl-opengl. PX_SOFTGL marks the place.
"""
import sys
undo = "undo" in sys.argv; p = sys.argv[1] + "/src/video/opengl.cpp"; s = open(p, encoding="utf-8").read(); a, b = "#ifndef GL_ALLOW_SOFTWARE_RENDERER", "#if 0 // PX_SOFTGL"
if undo: a, b = b, a
assert s.count(a) == 1, "opengl.cpp has changed"; open(p, "w", encoding="utf-8").write(s.replace(a, b)); print("undone" if undo else "done")
