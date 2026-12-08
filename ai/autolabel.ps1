param([string]$DatasetRoot, [string]$OutRoot)
# Kırmızı kapsülün etrafındaki kutuyu otomatik bulur ve YOLO formatında veri seti üretir.
# Sınıflar: 0 = saglam, 1 = hatali (klasör adından)
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public static class RedBox {
    // Dönüş: {x1, y1, x2, y2, hücreSayısı} (piksel) veya null
    public static int[] Find(string path) {
        using (var bmp = new Bitmap(path)) {
            int w = bmp.Width, h = bmp.Height;
            var data = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            int stride = data.Stride;
            byte[] px = new byte[stride * h];
            Marshal.Copy(data.Scan0, px, 0, px.Length);
            bmp.UnlockBits(data);

            const int S = 2;                    // 2 px'lik ızgara
            int gw = w / S, gh = h / S;
            int yMin = (int)(gh * 0.22), yMax = (int)(gh * 0.92);  // üstteki Arduino/kablo bölgesini dışla
            bool[] red = new bool[gw * gh];
            for (int gy = yMin; gy < yMax; gy++) {
                int y = gy * S;
                for (int gx = 0; gx < gw; gx++) {
                    int i = y * stride + gx * S * 3;
                    int b = px[i], g = px[i + 1], r = px[i + 2];
                    if (r >= 90 && r > g + 45 && r > b + 45) red[gy * gw + gx] = true;
                }
            }

            // 8-komşuluk bağlı bileşenler
            int[] comp = new int[gw * gh];
            var boxes = new List<int[]>();     // {minx,miny,maxx,maxy,count}
            var q = new Queue<int>();
            int label = 0;
            for (int k = 0; k < red.Length; k++) {
                if (!red[k] || comp[k] != 0) continue;
                label++;
                int[] bb = { int.MaxValue, int.MaxValue, -1, -1, 0 };
                comp[k] = label; q.Enqueue(k);
                while (q.Count > 0) {
                    int c = q.Dequeue(); int cx = c % gw, cy = c / gw;
                    bb[0] = Math.Min(bb[0], cx); bb[1] = Math.Min(bb[1], cy);
                    bb[2] = Math.Max(bb[2], cx); bb[3] = Math.Max(bb[3], cy); bb[4]++;
                    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                        int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= gw || ny >= gh) continue;
                        int n = ny * gw + nx;
                        if (red[n] && comp[n] == 0) { comp[n] = label; q.Enqueue(n); }
                    }
                }
                boxes.Add(bb);
            }
            if (boxes.Count == 0) return null;
            boxes.Sort((a, b2) => b2[4].CompareTo(a[4]));
            int[] best = boxes[0];
            if (best[4] < 15) return null;     // ~60 px'ten küçük: ilaç değil
            int x1 = best[0], y1 = best[1], x2 = best[2], y2 = best[3], cnt = best[4];
            // Büyük bileşene yakın (beyaz iç/parlama ile bölünmüş) parçaları birleştir
            // Yalnızca ana bileşenin en az %20'si büyüklüğündeki parçalar birleştirilir:
            // raydaki küçük kırmızımsı yansımalar kutuyu büyütmesin
            const int near = 6;                // ızgara hücresi = 12 px
            int minMerge = Math.Max(8, best[4] / 5);
            for (int j = 1; j < boxes.Count; j++) {
                int[] o = boxes[j];
                if (o[4] < minMerge) continue;
                if (o[2] >= x1 - near && o[0] <= x2 + near && o[3] >= y1 - near && o[1] <= y2 + near) {
                    x1 = Math.Min(x1, o[0]); y1 = Math.Min(y1, o[1]);
                    x2 = Math.Max(x2, o[2]); y2 = Math.Max(y2, o[3]); cnt += o[4];
                }
            }
            // Piksele çevir + 6 px pay (kesik/beyaz uçları da kapsasın)
            int pad = 6;
            int px1 = Math.Max(0, x1 * S - pad), py1 = Math.Max(0, y1 * S - pad);
            int px2 = Math.Min(w - 1, x2 * S + S + pad), py2 = Math.Min(h - 1, y2 * S + S + pad);
            return new int[] { px1, py1, px2, py2, cnt, w, h };
        }
    }
}
"@

$classes = @{ 'saglam' = 0; 'hatali' = 1 }
Remove-Item $OutRoot -Recurse -Force -ErrorAction SilentlyContinue
foreach ($split in 'train','val') { foreach ($t in 'images','labels') { New-Item -ItemType Directory -Force "$OutRoot\$t\$split" | Out-Null } }
$report = New-Object System.Collections.Generic.List[string]
foreach ($cls in 'saglam','hatali') {
    $files = Get-ChildItem "$DatasetRoot\$cls" -Filter *.jpg | Sort-Object Name
    $i = 0
    foreach ($f in $files) {
        $i++
        $split = if ($i % 5 -eq 0) { 'val' } else { 'train' }   # her 5 fotoğraftan 1'i doğrulama
        $r = [RedBox]::Find($f.FullName)
        if ($r -eq $null) { $report.Add("NOBOX`t$cls`t$($f.Name)"); continue }
        $w = $r[5]; $h = $r[6]
        $cx = (($r[0] + $r[2]) / 2.0) / $w; $cy = (($r[1] + $r[3]) / 2.0) / $h
        $bw = ($r[2] - $r[0]) / [double]$w; $bh = ($r[3] - $r[1]) / [double]$h
        $inv = [Globalization.CultureInfo]::InvariantCulture
        $line = "{0} {1} {2} {3} {4}" -f $classes[$cls], $cx.ToString('F6',$inv), $cy.ToString('F6',$inv), $bw.ToString('F6',$inv), $bh.ToString('F6',$inv)
        Copy-Item $f.FullName "$OutRoot\images\$split\$($f.Name)"
        Set-Content -Path "$OutRoot\labels\$split\$($f.BaseName).txt" -Value $line -Encoding ascii
        $report.Add("OK`t$cls`t$split`t$($f.Name)`t$($r[0]),$($r[1]),$($r[2]),$($r[3])`tcells=$($r[4])")
    }
}
$report | Set-Content "$OutRoot\..\autolabel_report.tsv" -Encoding utf8
"OK: " + ($report | Where-Object { $_ -like 'OK*' }).Count
"NOBOX: " + ($report | Where-Object { $_ -like 'NOBOX*' }).Count
$report | Where-Object { $_ -like 'NOBOX*' }
