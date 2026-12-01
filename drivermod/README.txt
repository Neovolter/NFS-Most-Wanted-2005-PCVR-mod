Custom Animated Driver assets
==============================

ShowCustomDriverModel is off by default. The model, texture, rig and animation
payloads are proprietary third-party assets and are intentionally NOT bundled
with this public mod release.

To use the feature, place BOTH authorized files next to speed.exe:

  drivermod\driver-runtime.bin     (CDR1 fitted model and texture)
  drivermod\driver-animation.bin   (DRA2 separate overlay animation)

Do not copy assets from an incompatible car or driver project. Keep any fitted
assets you already have; installing or updating this pack does not replace the
drivermod folder.

If either file is absent, enabling Animated driver has no visible effect and the
VR log records a load failure. This is not a crash. See the upstream
EXPERIMENTAL-ANIMATED-DRIVER documentation for the asset export requirements.
