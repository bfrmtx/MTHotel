# Master Calibration Converter

## new format
contains amplitude [mV / nT] and phase [degrees] and standard deviations. 

## old format
contains amplitude [V/(nT * Hz)] and phase [degrees] and standard deviations.

Input database is in new format in input_new_format directory.

Output databases are written to output_numeric_new_format and output_numeric_old_format directories.

Converted databases are in numeric format, with amplitude and phase values stored as real numbers, serial and chopper values stored as integers.

## fluxgate

for harmony FGS-02, FGS-03e, FGS-04e and FGS-05e are created by theoretcial functions; we use Bartingtons factory Calibration

## call

simply call `julia convert_old_cal.jl` from the command line.
