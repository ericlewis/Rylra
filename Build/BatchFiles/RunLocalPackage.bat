pushd "%~dp0..\..\..\..\.."
call .\Engine\Build\BatchFiles\RunUAT.bat BuildCookRun -nop4 -project=./Samples/Games/Rylra/Rylra.uproject -cook -stage -archive -archivedirectory=./Samples/Games/Rylra/PackagedDev -package -compressed -pak -prereqs -targetplatform=Win64 -build -target=Rylra -clientconfig=Development -utf8output -compile
pause

