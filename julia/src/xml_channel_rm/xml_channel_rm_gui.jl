#!/usr/bin/env julia

using QML

include("xml_channel_rm.jl")

function dropped_xml(url)
    path = String(QML.toLocalFile(QUrl(String(url))))
    return lowercase(splitext(path)[2]) == ".xml" && isfile(path) ? path : ""
end

function remove_selected(path, ids)
    try
        main([String(path); split(String(ids))])
    catch err
        err isa Union{ErrorException,ArgumentError,SystemError,Base.IOError,EzXML.XMLError} || rethrow()
        return sprint(showerror, err)
    end
    return ""
end

if abspath(PROGRAM_FILE) == @__FILE__
    @qmlfunction dropped_xml remove_selected
    loadqml(joinpath(@__DIR__, "XmlChannelRemoval.qml"))
    exec()
end