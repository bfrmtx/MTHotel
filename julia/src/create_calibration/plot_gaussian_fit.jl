# plot and create a Gaussian fit
#=

$$e^{-\left(\frac{f}{f_c}\right)^{2}}$$

| sampling rate | cut-off frequency |
|---------------|-----------------|
| 1024 Hz       | 393 Hz          |
| 2048 Hz       | 786 Hz          |
| 4096 Hz       | 1570 Hz         |
| 8192 Hz       | 3140 Hz         |
| 16384 Hz      | 6261 Hz         |
| 32768 Hz      | 12370 Hz        |
| 65536 Hz      | 23600 Hz        |
| 131072 Hz     | 41000 Hz        |
=#

using GLMakie
using JSON3

datetime = "2026-10-01T11:35:28"
latitude = 52.23835722222223
longitude = 10.488769722222223
elevation = 87.6
azimuth = 0.0
tilt = 0.0
resistance = 0.0
units = "mV/km"
id = ""
filter = "ADB-LF,div-1,gain_1_1,gain_2_1"
source = ""
sensor = "AD7771"
serial = 1
chopper = 0
units_frequency = "Hz"
units_amplitude = "mV"
units_phase = "degrees"
datetime = "1970-01-01T00:00:00"
Operator = ""
sampling_rate = 32768  # param -fs
fc = 12370  # param -fc
f_min = 1
f_max = sampling_rate / 2

decades = log10(f_max / f_min)
f = 10 .^ range(log10(f_min), log10(f_max), length=ceil(Int, 10 * decades) + 1)
H = exp.(-(f ./ fc).^2)
phase = zeros(length(f))

calibration = (
    sensor = sensor,
    serial = serial,
    chopper = chopper,
    units_frequency = units_frequency,
    units_amplitude = units_amplitude,
    units_phase = units_phase,
    datetime = datetime,
    Operator = Operator,
    f = collect(f),
    a = H,
    p = phase,
)
header = (
    datetime = datetime,
    latitude = latitude,
    longitude = longitude,
    elevation = elevation,
    azimuth = azimuth,
    tilt = tilt,
    resistance = resistance,
    units = units,
    id = id,
    filter = filter,
    source = source,
    sensor_calibration = calibration,
)
json_path = joinpath(@__DIR__, "gauss_cal_$(sensor)_$(sampling_rate)Hz.json")
open(json_path, "w") do io
    JSON3.pretty(io, header)
    println(io)
end

fig = Figure()
ax = Axis(
    fig[1, 1],
    xlabel = "Frequency (Hz)",
    ylabel = "Amplitude",
    title = "Gauss Cal $(sensor) ($(sampling_rate) Hz)",
    xscale = log10,
)
lines!(ax, f, H)
screen = display(fig)
wait(screen)
# export as JSON
