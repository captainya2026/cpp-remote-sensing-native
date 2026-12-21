param([Parameter(Mandatory)][string]$Source)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$dest=Join-Path $root 'runtime'
$lib=Join-Path $Source 'build/gis-env/Lib/site-packages'
foreach($dir in 'bin','proj','gdal','certs'){New-Item -ItemType Directory -Force (Join-Path $dest $dir) | Out-Null}
Copy-Item "$lib/rasterio.libs/*.dll" "$dest/bin" -Force
Copy-Item "$lib/onnxruntime/capi/onnxruntime*.dll" "$dest/bin" -Force
Copy-Item "$lib/rasterio/proj_data/*" "$dest/proj" -Recurse -Force
Copy-Item "$lib/rasterio/gdal_data/*" "$dest/gdal" -Recurse -Force
Copy-Item "$lib/certifi/cacert.pem" "$dest/certs" -Force
foreach($dir in 'models','datasets'){
 New-Item -ItemType Directory -Force "$root/$dir" | Out-Null
 Copy-Item "$Source/$dir/*" "$root/$dir" -Recurse -Force
}
New-Item -ItemType Directory -Force "$root/build" | Out-Null
Copy-Item "$Source/build/json.hpp","$Source/build/onnxruntime_c_api.h" "$root/build" -Force
