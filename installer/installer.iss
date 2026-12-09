; Installer TELISIK (Inno Setup 6). Dibangun oleh rilis.sh:
;   ISCC.exe /DVersi=<versi> installer\installer.iss
; Isi diambil dari dist\TELISIK-<versi>\ hasil paket.sh.

#ifndef Versi
  #error Jalankan dengan /DVersi=<versi>, mis. lewat rilis.sh
#endif
#define Sumber "..\dist\TELISIK-" + Versi
; Teks lisensi yang ditampilkan; versi Rust memberi /DLisensi=..\rust\LISENSI.txt
#ifndef Lisensi
  #define Lisensi "..\LISENSI.txt"
#endif

[Setup]
; AppId jangan diubah: dipakai Windows untuk mengenali TELISIK saat pembaruan dan pencopotan
AppId={{38F7F91F-B3FB-4486-998A-8669DBFEDDE0}
AppName=TELISIK
AppVersion={#Versi}
AppVerName=TELISIK {#Versi}
AppPublisher=Anugrah Sejahtera
VersionInfoVersion={#Versi}
VersionInfoCompany=Anugrah Sejahtera
VersionInfoDescription=Pemasang TELISIK
DefaultDirName={autopf}\TELISIK
DefaultGroupName=TELISIK
DisableProgramGroupPage=yes
LicenseFile={#Lisensi}
OutputDir=..\dist
OutputBaseFilename=TELISIK-{#Versi}-setup
SetupIconFile=..\res\telisik.ico
UninstallDisplayIcon={app}\telisik.exe
UninstallDisplayName=TELISIK {#Versi}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
ChangesAssociations=yes
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "id"; MessagesFile: "Indonesian.isl"

[Tasks]
Name: "desktop"; Description: "Buat pintasan di Desktop"; GroupDescription: "Pintasan:"
Name: "kaitdwg"; Description: "Buka berkas .dwg dengan TELISIK"; GroupDescription: "Kaitan berkas (boleh tidak dipilih):"; Flags: unchecked
Name: "kaitdxf"; Description: "Buka berkas .dxf dengan TELISIK"; GroupDescription: "Kaitan berkas (boleh tidak dipilih):"; Flags: unchecked

[Files]
Source: "{#Sumber}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\TELISIK"; Filename: "{app}\telisik.exe"
Name: "{group}\Lisensi TELISIK"; Filename: "{app}\LISENSI.txt"
Name: "{group}\Copot TELISIK"; Filename: "{uninstallexe}"
Name: "{autodesktop}\TELISIK"; Filename: "{app}\telisik.exe"; Tasks: desktop

[Registry]
; Jenis berkas TELISIK; kaitan .dwg/.dxf hanya dibuat bila dipilih, dan dibersihkan saat dicopot
Root: HKA; Subkey: "Software\Classes\TELISIK.Gambar"; ValueType: string; ValueName: ""; ValueData: "Gambar DWG/DXF"; Flags: uninsdeletekey; Tasks: kaitdwg kaitdxf
Root: HKA; Subkey: "Software\Classes\TELISIK.Gambar\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\telisik.exe,0"; Tasks: kaitdwg kaitdxf
Root: HKA; Subkey: "Software\Classes\TELISIK.Gambar\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\telisik.exe"" ""%1"""; Tasks: kaitdwg kaitdxf
Root: HKA; Subkey: "Software\Classes\.dwg\OpenWithProgids"; ValueType: string; ValueName: "TELISIK.Gambar"; ValueData: ""; Flags: uninsdeletevalue; Tasks: kaitdwg
Root: HKA; Subkey: "Software\Classes\.dwg"; ValueType: string; ValueName: ""; ValueData: "TELISIK.Gambar"; Flags: uninsdeletevalue; Tasks: kaitdwg
Root: HKA; Subkey: "Software\Classes\.dxf\OpenWithProgids"; ValueType: string; ValueName: "TELISIK.Gambar"; ValueData: ""; Flags: uninsdeletevalue; Tasks: kaitdxf
Root: HKA; Subkey: "Software\Classes\.dxf"; ValueType: string; ValueName: ""; ValueData: "TELISIK.Gambar"; Flags: uninsdeletevalue; Tasks: kaitdxf

[Run]
Filename: "{app}\telisik.exe"; Description: "Jalankan TELISIK sekarang"; Flags: nowait postinstall skipifsilent
