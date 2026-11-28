# cross build from x86_64 Linux (WSL) for the arm64 CardputerZero; active only when CZ_SYSROOT is set
import os

Import("env", "projenv")

# the app must not carry the build machine's folder names (a released app is public): later maps win over earlier ones
maps = ["-ffile-prefix-map=%s=%s" % pair for pair in ((os.path.expanduser("~"), "~"), (env.subst("$PROJECT_DIR"), "."))]
for e in [env, projenv, DefaultEnvironment()] + [lb.env for lb in env.GetLibBuilders()]:
    e.Append(CCFLAGS=maps, ASFLAGS=maps)

root = os.environ.get("CZ_SYSROOT")
if root:
    flags = ["--sysroot=" + root]
    for e in [env, projenv, DefaultEnvironment()] + [lb.env for lb in env.GetLibBuilders()]:
        e.Replace(CC="aarch64-linux-gnu-gcc", CXX="aarch64-linux-gnu-g++", LINK="aarch64-linux-gnu-g++",
                  AR="aarch64-linux-gnu-ar", RANLIB="aarch64-linux-gnu-ranlib")
        # the portable build adds -I/usr/include: that is the x86 host here, point it into the sysroot
        e.Replace(CPPPATH=[root + str(i) if str(i).startswith("/usr/include") else i for i in e.get("CPPPATH", [])])
        e.Replace(CCFLAGS=["-I" + root + str(f)[2:] if str(f).startswith("-I/usr/include") else f for f in e.get("CCFLAGS", [])])
        e.Append(CCFLAGS=flags, LINKFLAGS=flags, ASFLAGS=flags)
    print("cross build for arm64, sysroot " + root)
