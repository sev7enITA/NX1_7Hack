# 7Hack 1.6.2 · Samsung NX1 field-test prerelease

7Hack is an independent SD-boot extension for the Samsung NX1 running official Samsung firmware 1.41. This prerelease provides a complete English SD-card ZIP for field testing. Use a camera-formatted spare SD card and follow READ-ME-FIRST.txt in the archive.

## Save Logs to SD

In **System → Status & Log → Save Logs to SD**, the export now records the result for each diagnostic file in `export-status.tsv`. An optional log that has not been produced is listed as `missing`. If copying a present log fails, the action reports an incomplete export and returns a failure status. Successfully copied files and source logs are retained, and partial copies stay out of the bundle. Each run gets its own directory, including consecutive exports started in the same second.

## Lab results

The packaged ARM BusyBox passed the normal export, a short write while copying `power-b4.tsv`, and the optional absent-trace case. All 110 fixture checks passed across 104 menu actions, including six expected refusals. The archived results also cover touch-session, large JPEG crop, MP4, power trace and log export regressions.

## Field verification

After cold boot, confirm version 1.6.2 in About. Open Mods and Camera Status by touch, compare JPEG previews, then test the LCD/EVF transition and shutdown. With the supplied POWER-TRACE marker active, run Save Logs to SD during the first ten minutes. Verify the export status for `power-b4.tsv` and preserve the original logs if you observe a black display or a flashing rear indicator.

[Italian video checklist](docs/1.6.2-AGENDA-VIDEO-IT.md)
