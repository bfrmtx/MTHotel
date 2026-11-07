using SQLite

# Your baseline 4x filter coefficients (71 taps)
h_4x = [
    6.854913864000e-06, 2.933716833000e-05, 8.267682092000e-05, 1.822009396000e-04,
    3.346982688000e-04, 5.253549867000e-04, 7.050447753000e-04, 7.848495715000e-04,
    6.456473839000e-04, 1.680573886000e-04, -7.184734519000e-04, -1.978042517000e-03,
    -3.421991913000e-03, -4.698704960000e-03, -5.340810348000e-03, -4.877338474000e-03,
    -2.996021341000e-03, 2.840936053000e-04, 4.488289189000e-03, 8.671796886000e-03,
    1.155862537000e-02, 1.183726918000e-02, 8.564797604000e-03, 1.581379992000e-03,
    -8.191622918000e-03, -1.869064668000e-02, -2.696017386000e-02, -2.970906692000e-02,
    -2.407566432000e-02, -8.426506187000e-03, 1.702308969000e-02, 4.995732286000e-02,
    8.618845263000e-02, 1.203573989000e-01, 1.469705098000e-01, 1.615376929000e-01,
    1.615376929000e-01, 1.469705098000e-01, 1.203573989000e-01, 8.618845263000e-02,
    4.995732286000e-02, 1.702308969000e-02, -8.426506187000e-03, -2.407566432000e-02,
    -2.970906692000e-02, -2.696017386000e-02, -1.869064668000e-02, -8.191622918000e-03,
    1.581379992000e-03, 8.564797604000e-03, 1.183726918000e-02, 1.155862537000e-02,
    8.671796886000e-03, 4.488289189000e-03, 2.840936053000e-04, -2.996021341000e-03,
    -4.877338474000e-03, -5.340810348000e-03, -4.698704960000e-03, -3.421991913000e-03,
    -1.978042517000e-03, -7.184734519000e-04, 1.680573886000e-04, 6.456473839000e-04,
    7.848495715000e-04, 7.050447753000e-04, 5.253549867000e-04, 3.346982688000e-04,
    1.822009396000e-04, 8.267682092000e-05, 2.933716833000e-05
]
# an added 6.854913864000e-06 at the end would make an even filter. That is possible, but not desired for integer group delay ((N-1)/2).
#
# normalize the filter coefficients to sum to 1
h_4x ./= sum(h_4x)

"""
    scale_to_integer_delay(h, M)

Scales up filter coefficients `h` by factor `M`, forcing the final 
combined filter to have an ODD number of taps for a clean integer group delay.
"""
function scale_to_integer_delay(h::Vector{Float64}, M::Int)
    len_h = length(h)

    # Part A: Zero-stuffing
    # Instead of ending strictly at the last coefficient, we expand the array 
    # by 1 extra trailing zero slot to align structural symmetry perfectly.
    len_stuffed = (len_h - 1) * M + 2
    h_stuffed = zeros(Float64, len_stuffed)

    for i in 1:len_h
        h_stuffed[(i-1)*M+1] = h[i]
    end

    # Part B: Make an ODD length Type I Sinc Interpolator
    N_sinc = 8 * M + 1  # Note the +1 to force an odd length
    h_sinc = zeros(Float64, N_sinc)
    center = (N_sinc + 1) / 2 # Center sample is exactly an integer index

    for n in 1:N_sinc
        t = n - center
        sinc_val = t == 0.0 ? 1.0 : sin(π * t / M) / (π * t / M)
        window = 0.5 * (1.0 + cos(2 * π * t / (N_sinc - 1)))
        h_sinc[n] = sinc_val * window
    end
    h_sinc ./= sum(h_sinc)

    # Part C: Linear Convolution
    # Even stuffed len (286) + Odd sinc len (33) - 1 = Odd total len (318) -> Wait, let's fix the math
    # 286 + 33 - 1 = 318 (Even). We drop the very last padding sample from the final convolution 
    # to maintain strict mathematical Type I odd symmetry!
    len_raw = len_stuffed + N_sinc - 1
    h_raw = zeros(Float64, len_raw)

    for i in 1:len_stuffed
        for j in 1:N_sinc
            h_raw[i+j-1] += h_stuffed[i] * h_sinc[j]
        end
    end

    # Truncate the single silent boundary sample to guarantee an odd-length array
    h_new = h_raw[1:(end-1)]

    return h_new
end

# Generate the integer delay variants
h_16x_int = scale_to_integer_delay(h_4x, 4)
h_64x_int = scale_to_integer_delay(h_4x, 16)

# Calculate and display the final delays
delay_4x = (length(h_4x) - 1) ÷ 2
delay_16x = (length(h_16x_int) - 1) ÷ 2
delay_64x = (length(h_64x_int) - 1) ÷ 2

# check if the generated filters indeed have odd lengths
println("4x Filter Odd Length Check: ", isodd(length(h_4x)))
println("16x Filter Odd Length Check: ", isodd(length(h_16x_int)))
println("64x Filter Odd Length Check: ", isodd(length(h_64x_int)))

println("--- Results for Integer Delay ---")
println("4x Filter: Length = ", length(h_4x), " taps | Group Delay = ", delay_4x, " samples")
println("16x Filter: Length = ", length(h_16x_int), " taps | Group Delay = ", delay_16x, " samples")
println("64x Filter: Length = ", length(h_64x_int), " taps | Group Delay = ", delay_64x, " samples")

println("Sum of 4x filter coefficients: ", sum(h_4x))
println("Sum of 16x filter coefficients: ", sum(h_16x_int))
println("Sum of 64x filter coefficients: ", sum(h_64x_int))

# Julia pattern for exit with pre-defined Y / y / enter
println("Store in new database if needed? [Y/n]")
answer = lowercase(strip(readline()))
if !(answer in ("", "y"))
    println("Filters were not saved.")
    exit()
end

db_path = joinpath(@__DIR__, "filter.db")
if isfile(db_path)
    rm(db_path)
end
db = SQLite.DB(db_path)
try
    SQLite.transaction(db) do
        for (table, coefficients) in (("mtx4", h_4x), ("mtx16", h_16x_int), ("mtx64", h_64x_int))
            SQLite.DBInterface.execute(db, "CREATE TABLE \"$table\" (coeff REAL NOT NULL)")
            stmt = SQLite.Stmt(db, "INSERT INTO \"$table\" (coeff) VALUES (?)")
            try
                for coefficient in coefficients
                    SQLite.DBInterface.execute(stmt, (coefficient,))
                end
            finally
                SQLite.DBInterface.close!(stmt)
            end
        end
    end
finally
    SQLite.close(db)
end
println("Stored filters in $db_path")
println("do you want to load and rescale old filters? [Y/n]")
answer = lowercase(strip(readline()))
if !(answer in ("", "y"))
    println("Old filters were not loaded.")
    exit()
end
# old filters to load and rescale to sum 1
# mtx2, mtx8, mtx10, mtx15, mtx25, mtx32
hx_2 = []
hx_8 = []
hx_10 = []
hx_15 = []
hx_25 = []
hx_32 = []

# database: script_directory/old_original/filter.db
old_db_path = joinpath(@__DIR__, "old_original", "filter.db")
if !isfile(old_db_path)
    println("Old filter database not found at $old_db_path")
    exit()
end

old_db = SQLite.DB(old_db_path)
try
    for table in ("mtx2", "mtx8", "mtx10", "mtx15", "mtx25", "mtx32")
        if SQLite.DBInterface.execute(old_db, "SELECT name FROM sqlite_master WHERE type='table' AND name='$table'") |> collect |> isempty
            println("Table $table not found in old database.")
            continue
        end
        coefficients = [row.coeff for row in SQLite.DBInterface.execute(old_db, "SELECT coeff FROM \"$table\" ORDER BY rowid")]
        coefficients ./= sum(coefficients)
        println("Loaded and normalized $table")
        if table == "mtx2"
            global hx_2 = coefficients
        elseif table == "mtx8"
            global hx_8 = coefficients
        elseif table == "mtx10"
            global hx_10 = coefficients
        elseif table == "mtx15"
            global hx_15 = coefficients
        elseif table == "mtx25"
            global hx_25 = coefficients
        elseif table == "mtx32"
            global hx_32 = coefficients
        end
    end
finally
    SQLite.close(old_db)
end

# loop through the loaded old filters and scale them to sum 1
for (name, hx) in (("mtx2", hx_2), ("mtx8", hx_8), ("mtx10", hx_10), ("mtx15", hx_15), ("mtx25", hx_25), ("mtx32", hx_32))
    if !isempty(hx)
        hx ./= sum(hx)
        println("Rescaled $name")
    end
end
# At this point, all old filters have been loaded, normalized, and rescaled to sum 1.
# now we add them to filter.db in the current script directory
new_db_path = joinpath(@__DIR__, "filter.db")
if !isfile(new_db_path)
    println("filter.db should exist!, exit")
    exit()
end
new_db = SQLite.DB(new_db_path)
try
    SQLite.transaction(new_db) do
        for (table, coefficients) in (("mtx2", hx_2), ("mtx8", hx_8), ("mtx10", hx_10), ("mtx15", hx_15), ("mtx25", hx_25), ("mtx32", hx_32))
            if !isempty(coefficients)
                SQLite.DBInterface.execute(new_db, "CREATE TABLE \"$table\" (coeff REAL NOT NULL)")
                stmt = SQLite.Stmt(new_db, "INSERT INTO \"$table\" (coeff) VALUES (?)")
                try
                    for coefficient in coefficients
                        SQLite.DBInterface.execute(stmt, (coefficient,))
                    end
                finally
                    SQLite.DBInterface.close!(stmt)
                end
            end
        end
    end
finally
    SQLite.close(new_db)
end
println("Stored old filters in $new_db_path")

