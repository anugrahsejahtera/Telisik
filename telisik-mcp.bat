@echo off
rem Server MCP TELISIK untuk Claude Desktop (stdio). Memakai DLL Qt dari MSYS2.
set PATH=C:\msys64\ucrt64\bin;%PATH%
"%~dp0build\telisik-mcp.exe" %*
