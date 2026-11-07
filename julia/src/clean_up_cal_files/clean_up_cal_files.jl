# Script to clean up calibration files which have been re-calibrated
# we have files like MFS06286R1.TXT and MFS06286R2.TXT and MFS06286.TXT
# first part is the same MFS06286
# the R1, R2 indicate re-calibrated versions
# we want to keep only the latest version and remove the older ones

function clean_up_cal_files(directory)
    isdir(directory) || error("Calibration directory does not exist: $directory")

    grouped_files = Dict{Tuple{String,String},Vector{Tuple{Int,String}}}()
    for (root, _, filenames) in walkdir(directory)
        for filename in filenames
            stem, extension = splitext(filename)
            lowercase(extension) == ".txt" || continue

            match_result = match(r"^(.*)R(\d+)$"i, stem)
            base, revision = isnothing(match_result) ?
                (stem * extension, 0) :
                (match_result.captures[1] * extension, parse(Int, match_result.captures[2]))
            key = (root, lowercase(base))

            if !haskey(grouped_files, key)
                grouped_files[key] = Tuple{Int,String}[]
            end
            push!(grouped_files[key], (revision, joinpath(root, filename)))
        end
    end

    removed_files = String[]
    for files in values(grouped_files)
        latest_revision = maximum(first.(files))
        for (revision, file) in files
            if revision < latest_revision
                println("Removing $file")
                rm(file)
                push!(removed_files, file)
            end
        end
    end

    isempty(removed_files) && println("No superseded calibration files found under $directory")
    return removed_files
end

if abspath(PROGRAM_FILE) == @__FILE__
    clean_up_cal_files("/home/bfr/caldb/")
end