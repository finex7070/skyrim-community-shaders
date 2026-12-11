DLSS Frame Generation - NVIDIA files (not included)
====================================================

This mod ships no NVIDIA DLLs. Put these files into this folder:

    Data\Shaders\Upscaling\Streamline-DLSSG\

Mod Organizer 2 / Vortex: best as a separate mod with this folder structure.

1. Download the Streamline SDK (2.11 or newer; 2.14.16 recommended):
   https://github.com/NVIDIA-RTX/Streamline/releases

2. From its bin\x64 folder (not bin\x64\development) copy these eight:
       sl.interposer.dll  sl.common.dll  sl.dlss.dll     sl.dlss_g.dll
       sl.reflex.dll      sl.pcl.dll     nvngx_dlss.dll  nvngx_dlssg.dll
   All sl.*.dll must come from the same release.

3. Check: CS menu > Upscaling > "DLSS Frame Generation Runtime" lists
   every file found, its version and what is missing.
   Empty or incomplete folder: CS behaves as before, DLSS-G is unavailable.

Newer DLSS DLLs (optional) - replace nvngx_dlss.dll / nvngx_dlssg.dll:
   https://www.techpowerup.com/download/nvidia-dlss-dll/
   https://www.techpowerup.com/download/nvidia-dlss-3-frame-generation-dll/

Optional - more than 2x on RTX 40 (or DLSS-G on RTX 20/30):
   MFG Unlocker - not required, not detected.
   https://github.com/dashdogy/MFG-Unlocker/releases
   - Rename MFGUnlocker.dll to winmm.dll, put it next to SkyrimSE.exe.
   - nvngx_dlssg.dll must be on its version list (310.9.16 from
     Streamline 2.14.16 is).
   - Pick 3x-6x or Dynamic in the CS menu; leave the unlocker on "Follow game".
   Remove winmm.dll to undo.
