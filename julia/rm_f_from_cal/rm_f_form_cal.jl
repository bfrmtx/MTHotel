#!/usr/bin/env julia

# Find or remove malformed calibration frequencies from XML files.
#
# Detection:
#   julia rm_f_form_cal.jl file1.xml file2.xml
#
# Removal (creates file.xml.bak before rewriting file.xml):
#   julia rm_f_form_cal.jl 44 file1.xml file2.xml

const CALDATA_PATTERN = r"<caldata\b[^>]*>.*?</caldata>"s
const CALIBRATION_PATTERN = r"<calibration(?:\s+[^>]*)?>.*?</calibration>"s
const CALDATA_OPENING_TAG_PATTERN = r"^<caldata\b[^>]*>"
const FREQUENCY_PATTERN = r"<c1\b[^>]*\bunit\s*=\s*[\"']Hz[\"'][^>]*>\s*([^<]+?)\s*</c1>"s

function caldata_group(caldata::AbstractString, path::AbstractString)
    opening_tag = match(CALDATA_OPENING_TAG_PATTERN, caldata)
    isnothing(opening_tag) && error("invalid caldata block in $path")
    return opening_tag.match
end

function frequency_from_caldata(caldata::AbstractString, path::AbstractString)
    match_result = match(FREQUENCY_PATTERN, caldata)
    isnothing(match_result) && return nothing

    frequency_text = strip(only(match_result.captures))
    frequency = tryparse(Float64, frequency_text)
    isnothing(frequency) && error("invalid calibration frequency \"$frequency_text\" in $path")
    isfinite(frequency) || error("non-finite calibration frequency \"$frequency_text\" in $path")

    return frequency
end

function first_non_ascending_frequency(xml::AbstractString, path::AbstractString)
    for calibration_match in eachmatch(CALIBRATION_PATTERN, xml)
        previous_frequency = nothing
        previous_group = nothing
        for caldata_match in eachmatch(CALDATA_PATTERN, calibration_match.match)
            caldata = caldata_match.match
            group = caldata_group(caldata, path)
            frequency = frequency_from_caldata(caldata, path)
            isnothing(frequency) && continue

            if group != previous_group && !isnothing(previous_group)
                previous_frequency = nothing
            end
            if !isnothing(previous_frequency) && frequency <= previous_frequency
                return frequency
            end
            previous_frequency = frequency
            previous_group = group
        end
    end
    return nothing
end

function remove_frequency(xml::AbstractString, path::AbstractString, target_frequency::Float64)
    removed_count = Ref(0)
    rewritten_xml = replace(xml, CALDATA_PATTERN => function (caldata_match)
        frequency = frequency_from_caldata(caldata_match, path)
        if !isnothing(frequency) && frequency == target_frequency
            removed_count[] += 1
            return ""
        end
        return caldata_match
    end)
    return rewritten_xml, removed_count[]
end

function usage()
    println(stderr, "usage: julia rm_f_form_cal.jl [frequency] file1.xml [file2.xml ...]")
end

function main(arguments::Vector{String})
    isempty(arguments) && (usage(); return 1)

    target_frequency = tryparse(Float64, first(arguments))
    if isnothing(target_frequency)
        files = arguments
        for path in files
            isfile(path) || error("XML file does not exist: $path")
            frequency = first_non_ascending_frequency(read(path, String), path)
            !isnothing(frequency) && println(frequency)
        end
        return 0
    end

    isfinite(target_frequency) || error("frequency must be finite: $(first(arguments))")
    files = arguments[2:end]
    isempty(files) && (usage(); return 1)

    for path in files
        isfile(path) || error("XML file does not exist: $path")
        xml = read(path, String)
        rewritten_xml, removed_count = remove_frequency(xml, path, target_frequency)
        if removed_count == 0
            println(stderr, "$path: no caldata found at $target_frequency Hz")
            continue
        end

        backup_path = "$path.bak"
        ispath(backup_path) && error("backup already exists: $backup_path")
        cp(path, backup_path)
        write(path, rewritten_xml)
        println("$path: removed $removed_count caldata block(s) at $target_frequency Hz")
    end
    return 0
end

(abspath(PROGRAM_FILE) == @__FILE__) && exit(main(ARGS))