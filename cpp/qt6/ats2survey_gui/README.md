# ATS to survey GUI

The GUI runs the `ats2survey` command-line converter, which must be installed
alongside it. Select or drop an input directory and choose whether it is an old
survey (`-s` / `-u`) or a single directory (`-i` / `-o`). The output defaults to
`ats2atss` in the user's home directory and can be changed or dropped in.
An explicit start run passes `-r`; Automatic retains the command-line default:
the next available survey run, or no run subdirectory for a single directory.
The output pane displays both standard output and errors. A zero exit code does
not guarantee every station converted successfully, so check the output.
Closing during conversion can stop the process and leave incomplete output.
