"""
This module provides functionality to convert new calibration formats to the old format.
The amplitude `a` is divided by its frequency `f`, then `a` and `da` are
divided by 1000 to obtain the old-format values.
"""

using SQLite

const SOURCE_DATABASE = joinpath(@__DIR__, "input_new_format", "master_calibration.db")
const OUTPUT_DATABASE = joinpath(@__DIR__, "output_numeric_old_format", "master_calibration.sql3")
const CALIBRATION_COLUMNS = ("serial", "chopper", "f", "a", "p", "da", "dp")

quote_identifier(identifier::AbstractString) = "\"" * replace(identifier, "\"" => "\"\"") * "\""

function parse_finite_float(value, table::AbstractString, rowid::Integer, column::AbstractString)
    value === missing && error("$table row $rowid has a missing $column value")

    parsed = tryparse(Float64, String(value))
    parsed === nothing && error("$table row $rowid has a non-numeric $column value: $value")
    isfinite(parsed) || error("$table row $rowid has a non-finite $column value: $value")
    return parsed
end

function parse_integer(value, table::AbstractString, rowid::Integer, column::AbstractString)
    value === missing && error("$table row $rowid has a missing $column value")

    parsed = tryparse(Int64, String(value))
    parsed === nothing && error("$table row $rowid has a non-integer $column value: $value")
    return parsed
end

function calibration_tables(source_db)
    tables = String[]
    for row in SQLite.DBInterface.execute(
        source_db,
        "SELECT name FROM sqlite_master WHERE type = 'table' AND name <> ? ORDER BY name",
        ("noise_levels",),
    )
        push!(tables, row.name)
    end
    return tables
end

function validate_table_schema(source_db, table::AbstractString)
    columns = [
        row.name for row in SQLite.DBInterface.execute(
            source_db,
            "PRAGMA table_info($(quote_identifier(table)))",
        )
    ]
    columns == collect(CALIBRATION_COLUMNS) ||
        error("$table has unsupported columns: $(join(columns, ", "))")
end

function read_converted_rows(source_db, table::AbstractString)
    rows = NamedTuple[]
    query = "SELECT rowid, serial, chopper, f, a, p, da, dp FROM $(quote_identifier(table))"

    for row in SQLite.DBInterface.execute(source_db, query)
        frequency = parse_finite_float(row.f, table, row.rowid, "f")
        frequency != 0.0 || error("$table row $(row.rowid) has a zero f value")
        amplitude = parse_finite_float(row.a, table, row.rowid, "a")
        amplitude_error = parse_finite_float(row.da, table, row.rowid, "da")

        push!(
            rows,
            (
                serial=row.serial,
                chopper=row.chopper,
                f=row.f,
                a=string(amplitude / frequency / 1000.0),
                p=row.p,
                da=string(amplitude_error / 1000.0),
                dp=row.dp,
            ),
        )
    end
    return rows
end

function read_numeric_rows(source_db, table::AbstractString)
    rows = NamedTuple[]
    query = "SELECT rowid, serial, chopper, f, a, p, da, dp FROM $(quote_identifier(table))"

    for row in SQLite.DBInterface.execute(source_db, query)
        push!(
            rows,
            (
                serial=parse_integer(row.serial, table, row.rowid, "serial"),
                chopper=parse_integer(row.chopper, table, row.rowid, "chopper"),
                f=parse_finite_float(row.f, table, row.rowid, "f"),
                a=parse_finite_float(row.a, table, row.rowid, "a"),
                p=parse_finite_float(row.p, table, row.rowid, "p"),
                da=parse_finite_float(row.da, table, row.rowid, "da"),
                dp=parse_finite_float(row.dp, table, row.rowid, "dp"),
            ),
        )
    end
    return rows
end

function convert_calibration_database(source_path::AbstractString, output_path::AbstractString)
    isfile(source_path) || error("Source database not found: $source_path")

    source_db = SQLite.DB(source_path)
    try
        tables = calibration_tables(source_db)
        converted_rows = Dict{String,Vector{NamedTuple}}()

        for table in tables
            validate_table_schema(source_db, table)
            converted_rows[table] = read_converted_rows(source_db, table)
        end

        isfile(output_path) && rm(output_path)
        output_db = SQLite.DB(output_path)
        try
            SQLite.transaction(output_db) do
                for table in tables
                    quoted_table = quote_identifier(table)
                    SQLite.DBInterface.execute(
                        output_db,
                        "CREATE TABLE $quoted_table (serial INTEGER, chopper INTEGER, f REAL, a REAL, p REAL, da REAL, dp REAL)",
                    )

                    statement = SQLite.Stmt(
                        output_db,
                        "INSERT INTO $quoted_table (serial, chopper, f, a, p, da, dp) VALUES (?, ?, ?, ?, ?, ?, ?)",
                    )
                    try
                        for row in converted_rows[table]
                            SQLite.DBInterface.execute(
                                statement,
                                (row.serial, row.chopper, row.f, row.a, row.p, row.da, row.dp),
                            )
                        end
                    finally
                        SQLite.DBInterface.close!(statement)
                    end
                end
            end
        finally
            SQLite.close(output_db)
        end
    finally
        SQLite.close(source_db)
    end
end

# convert to numeric
const OUTPUT_DATABASE_NUMERIC = joinpath(@__DIR__, "output_numeric_new_format", "master_calibration.db")

function convert_calibration_database_to_numeric(source_path::AbstractString, output_path::AbstractString)
    isfile(source_path) || error("Source database not found: $source_path")

    source_db = SQLite.DB(source_path)
    try
        tables = calibration_tables(source_db)
        numeric_rows = Dict{String,Vector{NamedTuple}}()

        for table in tables
            validate_table_schema(source_db, table)
            numeric_rows[table] = read_numeric_rows(source_db, table)
        end

        mkpath(dirname(output_path))
        isfile(output_path) && rm(output_path)
        output_db = SQLite.DB(output_path)
        try
            SQLite.transaction(output_db) do
                for table in tables
                    quoted_table = quote_identifier(table)
                    SQLite.DBInterface.execute(
                        output_db,
                        "CREATE TABLE $quoted_table (serial INTEGER, chopper INTEGER, f REAL, a REAL, p REAL, da REAL, dp REAL)",
                    )

                    statement = SQLite.Stmt(
                        output_db,
                        "INSERT INTO $quoted_table (serial, chopper, f, a, p, da, dp) VALUES (?, ?, ?, ?, ?, ?, ?)",
                    )
                    try
                        for row in numeric_rows[table]
                            SQLite.DBInterface.execute(
                                statement,
                                (row.serial, row.chopper, row.f, row.a, row.p, row.da, row.dp),
                            )
                        end
                    finally
                        SQLite.DBInterface.close!(statement)
                    end
                end
            end
        finally
            SQLite.close(output_db)
        end
    finally
        SQLite.close(source_db)
    end
end

if abspath(PROGRAM_FILE) == @__FILE__
    convert_calibration_database(SOURCE_DATABASE, OUTPUT_DATABASE)
    println("Converted calibration database written to $OUTPUT_DATABASE")
    convert_calibration_database_to_numeric(SOURCE_DATABASE, OUTPUT_DATABASE_NUMERIC)
    println("Numeric calibration database written to $OUTPUT_DATABASE_NUMERIC")
end
