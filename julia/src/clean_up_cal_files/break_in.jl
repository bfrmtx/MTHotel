is_break_in(line) = strip(chomp(line)) == "BREAK IN"
is_frequency_header(line) = occursin(
    r"^FREQUENCY\s+MAGNITUDE\s+PHASE$",
    strip(chomp(line)),
)

function remove_break_in_lines(directory)
    isdir(directory) || error("Calibration directory does not exist: $directory")

    updated_files = String[]
    removed_lines = 0
    for (root, _, filenames) in walkdir(directory)
        for filename in filenames
            lowercase(splitext(filename)[2]) == ".txt" || continue

            file = joinpath(root, filename)
            lines = readlines(file; keep=true)
            output = String[]
            removed_from_file = 0
            for index in eachindex(lines)
                follows_frequency_header = index < length(lines) &&
                    is_frequency_header(lines[index + 1])
                if is_break_in(lines[index]) && follows_frequency_header
                    removed_from_file += 1
                else
                    push!(output, lines[index])
                end
            end

            if removed_from_file > 0
                open(file, "w") do io
                    foreach(line -> write(io, line), output)
                end
                push!(updated_files, file)
                removed_lines += removed_from_file
                println("Removed $removed_from_file BREAK IN line(s) from $file")
            end
        end
    end

    println("Removed $removed_lines BREAK IN line(s) from $(length(updated_files)) file(s)")
    return updated_files
end

if abspath(PROGRAM_FILE) == @__FILE__
    remove_break_in_lines("/home/bfr/caldb/")
end
