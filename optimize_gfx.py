Import("env")

HOT_MARKERS = ("lvgl", "tft_espi", "dime_ui.cpp", "main.cpp")

def boost_gfx_flags(env, node):
    p = str(node.get_abspath()).replace("\\", "/").lower()
    if any(m in p for m in HOT_MARKERS):
        ccflags = [f for f in env.get("CCFLAGS", []) if f != "-Os"]
        if "-O3" not in ccflags:
            ccflags.append("-O3")
        return env.Object(node, CCFLAGS=ccflags)
    return node

env.AddBuildMiddleware(boost_gfx_flags)
