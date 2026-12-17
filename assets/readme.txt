Mission-X v4 - the "random" pack (required)
============================================
The plugin copies this folder to Custom Scenery/missionx_v4/random when it is missing,
and again when pack_version.txt here holds a higher number than the installed one.
The generated missions in random/mission/ are never touched.

obj/   Mission-X markers (land_hover01.obj is the default land / hover marker, as in v3)
       and medevac objects. Missions point to them from their own pack folder:
       "../random/obj/land_hover01.obj". See obj/readme.txt for the 3D object credits.

Raise pack_version.txt whenever a file here changes.
