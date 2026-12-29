# mkb.sh NAME [RAYCASTFILE]: a bench player bin/NAME/K2XPC.exe, with another raycast_job.cpp if given
cd <scratch>/kdtree; . "<workspace>/spu-work/animation/env.sh"; py -3.14 -B var.py; S="<scratch>/kdtree"
py -3.14 -B mk.py out=$1/K2XPC.exe kdtree="$S/src/kdtree_s.cpp" ${2:+raycast_job="$2"} | tail -30
