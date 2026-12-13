# TJpgDec (vendored)

ChaN's Tiny JPEG Decompressor R0.03, the three files as shipped in Bodmer's
TJpg_Decoder 1.1.0 (PlatformIO registry `bodmer/TJpg_Decoder`). Only the plain C
decoder is used, not the Arduino wrapper, so it also builds in the host preview. Bodmer's copy adds a `swap` field to JDEC
that jd_prepare keeps, so callers must zero the JDEC first.

Licence (ChaN, kept as required): free software, no warranty, no restriction on
use; redistributions of source code must retain the copyright notice, which is
at the top of tjpgd.c and tjpgd.h.
