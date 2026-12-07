#!/usr/bin/env julia
# XML Channel RM module for handling XML channel removal operations in Julia
# call xml_channel_rm.jl measdoc_file.xml 5 6 7 
# min is 0, max is 7
# nodes are like <channel id="6"> ... </channel>
# inside <ATSWriter> <configuration> <channel id="6"> <ats_data_file>079_V01_C06_R000_THy_BH_32768H.ats</ats_data_file> you find an external ATS data file reference. this file has to be renamed to file.ats.bak before removing the channel node.
# we keep the original xml file as well as measdoc_file.xml.bak
# ***************************+
# Usage: julia xml_channel_rm.jl measdoc_file.xml 5 6 7
# Removes the given channel IDs (0-7) throughout the XML. The original XML
# and the selected channels' ATSWriter data files are kept with a .bak suffix.
using EzXML

function main(args)
    length(args) >= 2 || error("usage: julia xml_channel_rm.jl measdoc_file.xml CHANNEL [CHANNEL ...]")
    path = abspath(first(args))
    ids = map(args[2:end]) do arg
        id = tryparse(Int, arg)
        !isnothing(id) && 0 <= id <= 7 || error("expected a channel ID from 0 to 7, got '$arg'")
        return id
    end

    doc = readxml(path)
    channels = EzXML.Node[]
    files = Set{String}()
    for id in unique(ids)
        nodes = findall("//channel[@id='$id']", doc)
        isempty(nodes) && error("channel $id not found in $path")
        append!(channels, nodes)
        for ref in findall("//ATSWriter/configuration/channel[@id='$id']/ats_data_file", doc)
            name = strip(nodecontent(ref))
            isempty(name) && error("empty ats_data_file for channel $id in $path")
            push!(files, normpath(joinpath(dirname(path), name)))
        end
    end

    for file in files
        isfile(file) || error("referenced ATS file not found: $file")
        ispath("$file.bak") && error("backup already exists: $file.bak")
    end
    cp(path, "$path.bak")
    for file in files
        mv(file, "$file.bak")
    end
    foreach(unlink!, channels)
    write(path, doc)
    println("$path: removed $(length(channels)) channel nodes; backed up $(length(files)) ATS files")
end

(abspath(PROGRAM_FILE) == @__FILE__) && main(ARGS)