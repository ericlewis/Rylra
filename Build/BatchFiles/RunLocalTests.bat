pushd "%~dp0..\..\..\..\.."
call .\Engine\Build\BatchFiles\RunUAT.bat BuildGraph -Script=Samples/Games/Rylra/Build/RylraTests.xml -Target="BuildAndTest Rylra" -UseLocalBuildStorage
pause

