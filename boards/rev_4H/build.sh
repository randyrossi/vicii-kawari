#!/bin/sh
mkdir -p build

MAJ=1
MIN=20

ALL="MAINLH MAINLH-DOTC-1.2 MAINLH-DOTC-1.5"

for V in $ALL
do
   echo "Building $V..."

   cp ../../hdl/colors.bin .
   cp ../../hdl/luma_rev4.bin .
   cp ../../hdl/sine.bin .

   if [ "$1" = "sweep" ]
   then
      VERSION_MAJOR=${MAJ} VERSION_MINOR=${MIN} VARIANT=${V} make clean sweep > build/${V}.${MAJ}.${MIN}_sweep.log
   else
      VERSION_MAJOR=${MAJ} VERSION_MINOR=${MIN} VARIANT=${V} make clean all > build/${V}.${MAJ}.${MIN}.log
      cp outflow/vicii.timing.rpt build/${V}.${MAJ}.${MIN}.rpt
      mv outflow ${V}.${MAJ}.${MIN}_outflow
      mv work_pnr ${V}.${MAJ}.${MIN}_work_pnr
   fi
done
