#!/bin/sh

# use:
#    source ./env.sh [gcc12]
#
# CFLAGS as used for Vu+ uno 4K

# ARM based Chips (Broadcom Brahma-B15, based on Cortex-A15: ARMv7-A with NEON, VFPv4 and
# hardware integer divide (see 'idiva idivt' in /proc/cpuinfo). Needs a hard-float toolchain
# (arm-linux-gnueabihf). Do NOT use this for ARMv7-A CPUs without hardware divide (like a Cortex-A9).
export CPU_FLAGS="-mcpu=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=hard"

if [[ -n $1 && $1 = "gcc12" ]] ; then
  export CXXPREFIX=arm-linux-gnueabihf-
  export CXXSUFFIX=-12
  export CXX=$CXXPREFIX"g++"$CXXSUFFIX
elif [[ -n $1 && $1 = "stbgcc12" ]] ; then
  export CXXPREFIX=~/vu/opt/toolchains/stbgcc-12.4-2.0/bin/arm-linux-gnueabihf-
  export CXXSUFFIX=
  export CXX=$CXXPREFIX"c++"$CXXSUFFIX
elif [[ -n $1 && $1 = "gcc4" ]] ; then
  export CXXPREFIX=~/vu/opt/toolchains/stbgcc-4.8-1.7/bin/arm-linux-gnueabihf-
  export CXXSUFFIX=
  export CXX=$CXXPREFIX"c++"$CXXSUFFIX
else
  export CXXPREFIX=~/vu/opt/toolchains/stbgcc-8.3-2.0/bin/arm-linux-gnueabihf-
  export CXXSUFFIX=
  export CXX=$CXXPREFIX"c++"$CXXSUFFIX
fi
echo Using: $CXX
$CXX --version
