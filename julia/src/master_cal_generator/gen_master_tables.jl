using SQLite

const INPUT_DIRECTORY = joinpath(@__DIR__, "input_new_format")
const OUTPUT_DIRECTORY = joinpath(@__DIR__, "output_new")
const OUTPUT_DATABASE = joinpath(OUTPUT_DIRECTORY, "master_calibration.db")
const LEGACY_OUTPUT_DIRECTORY = joinpath(@__DIR__, "output_old")
const LEGACY_OUTPUT_DATABASE = joinpath(LEGACY_OUTPUT_DIRECTORY, "master_calibration.sql3")

const CALIBRATION_TABLE_SCHEMA = """
(
    serial INTEGER NOT NULL,
    chopper INTEGER NOT NULL,
    f REAL NOT NULL,
    a REAL NOT NULL,
    p REAL NOT NULL,
    da REAL NOT NULL,
    dp REAL NOT NULL
)
"""

quote_identifier(name::AbstractString) = "\"" * replace(name, "\"" => "\"\"") * "\""
quote_literal(value::AbstractString) = "'" * replace(value, "'" => "''") * "'"

function create_master_calibration_database()
    isdir(INPUT_DIRECTORY) ||
        error("Input directory does not exist: $INPUT_DIRECTORY")

    source_databases = sort(filter(endswith(".db"), readdir(INPUT_DIRECTORY; join = true)))
    isempty(source_databases) && error("No SQLite databases found in $INPUT_DIRECTORY")

    sensor_names = splitext.(basename.(source_databases)) .|> first

    mkpath(OUTPUT_DIRECTORY)
    mktempdir(OUTPUT_DIRECTORY) do temporary_directory
        temporary_database = joinpath(temporary_directory, "master_calibration.db")
        master_database = SQLite.DB(temporary_database)

        try
            for source_database in source_databases
                sensor_name = splitext(basename(source_database))[1]
                table_name = quote_identifier(sensor_name)

                SQLite.execute(
                    master_database,
                    "ATTACH DATABASE $(quote_literal(source_database)) AS source_database",
                )

                try
                    SQLite.execute(
                        master_database,
                        "CREATE TABLE $table_name $CALIBRATION_TABLE_SCHEMA",
                    )
                    SQLite.execute(
                        master_database,
                        "INSERT INTO $table_name SELECT * FROM source_database.$table_name",
                    )
                finally
                    SQLite.execute(master_database, "DETACH DATABASE source_database")
                end
            end
        finally
            close(master_database)
        end

        mv(temporary_database, OUTPUT_DATABASE; force = true)
    end

    return sensor_names
end

function create_legacy_master_calibration_database(sensor_names)
    isfile(OUTPUT_DATABASE) ||
        error("New-format master database does not exist: $OUTPUT_DATABASE")

    mkpath(LEGACY_OUTPUT_DIRECTORY)
    mktempdir(LEGACY_OUTPUT_DIRECTORY) do temporary_directory
        temporary_database = joinpath(temporary_directory, "master_calibration.sql3")
        legacy_database = SQLite.DB(temporary_database)

        try
            SQLite.execute(
                legacy_database,
                "ATTACH DATABASE $(quote_literal(OUTPUT_DATABASE)) AS source_database",
            )

            try
                for sensor_name in sensor_names
                    table_name = quote_identifier(sensor_name)
                    SQLite.execute(
                        legacy_database,
                        "CREATE TABLE $table_name $CALIBRATION_TABLE_SCHEMA",
                    )
                    SQLite.execute(
                        legacy_database,
                        """
                        INSERT INTO $table_name (serial, chopper, f, a, p, da, dp)
                        SELECT serial, chopper, f, a / 1000.0 / f, p, da / 1000.0, dp
                        FROM source_database.$table_name
                        """,
                    )
                end
            finally
                SQLite.execute(legacy_database, "DETACH DATABASE source_database")
            end
        finally
            close(legacy_database)
        end

        mv(temporary_database, LEGACY_OUTPUT_DATABASE; force = true)
    end
end

sensor_names = create_master_calibration_database()
create_legacy_master_calibration_database(sensor_names)