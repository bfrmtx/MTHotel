# Windows

Run `zwcl_build_release.bat`; it offers to run `zwcl_deploy_release.bat` after
installation. You can also run the deployment script separately. Both scripts load
their shared defaults from `zwcl_config.bat` in the same directory. The default
installation is `%USERPROFILE%\mtxsw\mthotel\install\MTHotel`;
the deployment is in `mthotel_zip_dir\mthotel` and the archive is `mthotel.zip`
under `%USERPROFILE%\mtxsw\mthotel`. Set `MTHOTEL_BASE` to change that root.
The scripts also accept `QTDIR`, `BOOST_ROOT`, `FFTW_ROOT`, and `SQLite3_ROOT`
to select dependency installations. Deployment requires 7-Zip.

On MSVC, `MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT` defaults to ON. `bin` contains
launchers, `libexec` contains the real programs, `lib` contains project and
dependency DLLs and Qt plugins, and `data` contains the databases. The launchers
add `lib` to the child process DLL search path; no system PATH changes are
needed. Use a clean install and deployment destination when switching from
the old flat layout. The deploy script refuses to overwrite an existing
deployment directory or archive.

Set `MTHOTEL_WINDOWS_SPLIT_DEPLOYMENT=OFF` in CMake to retain the previous
Windows installation layout. The deployment script requires the split layout.

Path environment:
```{text}
C:\Users\bfr\AppData\Local\Programs\Microsoft VS Code\bin
C:\Qt\6.10.2\msvc2022_64\bin
C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx86\x64
C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja
C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin
```

System Variables:

```{text}
Variable name: BOOST_ROOT
Variable value: C:/devel/boost

Variable name: VK_SDK_PATH
Variable value: C:\devel\VulkanSDK

Variable name: Vulkan_INCLUDE_DIR
Variable value: C:\devel\VulkanSDK\Include

Variable name: VULKAN_SDK
Variable value: C:\devel\VulkanSDK

```