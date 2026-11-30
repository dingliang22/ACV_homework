# HW2

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
./build/hw2/hw2
./build/hw2/hw2_opencv
```

- `main.cpp`：數字選單。
- `src/`、`include/`：程式實作與標頭。
- `config/`：三種方法使用的參數，選單 3 可重新調整。
- `hw2_img/`：全部輸入影像與對應遮罩。
- `hw2_img_result/`：只存報告用圖片；區域資料、SAD 與各階段計時直接印在終端機。

選單 1 為顏色基準，2 為道路結構法，3 調參，4 比較全部方法，5 執行台北影像，6 一次跑全部，0 離開。

選單 6 依序用三種方法處理四張作業圖，再用 combined 方法處理全部台北影像，包含骨架輸出；使用現有參數，不重新調參。也可用 `--action all`。執行範圍是目前啟動的手寫版或 OpenCV 版。

程式直接讀取 `hw2_img/` 中已備妥的 BMP，原始 JPG／PNG 也保留在同一個資料夾。手寫版自行讀寫未壓縮 RGB24／RGB32 BMP，不需要轉檔工具或 OpenCV。

台北加分題截圖放在 `hw2_img/`，選單 5 直接讀 PNG 或 BMP。命名為 `<情境名稱>_<比例尺>m.png`，例如：

| 情境 | 20m | 50m | 100m |
|---|---|---|---|
| 密集市區 | urban_20m.png | urban_50m.png | urban_100m.png |
| 彎曲山路 | mountain_20m.png | mountain_50m.png | mountain_100m.png |
| 河岸與橋梁 | riverside_20m.png | riverside_50m.png | riverside_100m.png |
| 樹木遮蔽道路 | trees_20m.png | trees_50m.png | trees_100m.png |

情境名稱可自行更換（例如 `daan`），同一地點三張使用相同名稱、中心位置與圖片尺寸。比例尺是 Google Maps 比例尺標示，使用無地名標籤的衛星圖。程式自動掃描情境名稱，提醒缺少的比例尺，檢查同組圖片尺寸。原本 `area1` 等名稱也可以用；同組同尺度不要同時放 PNG 與 BMP。

PNG 支援一般非交錯掃描截圖（RGB、RGBA、灰階、調色盤），透明度忽略；交錯掃描 PNG 會提示重新儲存。PNG 解碼使用自行實作的 C++，不新增外部函式庫或轉檔步驟。讀圖依據：[PNG 規格](https://www.w3.org/TR/png-3/)、[DEFLATE 規格](https://www.rfc-editor.org/rfc/rfc1951)。

加分題沿用 `config/combined.txt` 的參數，不會自動重新訓練。作業允許套用或修改原方法，因此台北影像可以另行調整；只有 `urban_grid` 測試題明確要求沿用訓練方法與參數。沒有機器學習模型。答案遮罩非必要；有的話命名為 `urban_20m_mask.png`（或 BMP）。

新結果位於 `hw2_img_result/manual/` 與 `hw2_img_result/opencv/`，每張輸入只輸出四張圖：

- `binary.bmp`：初始高門檻二值圖。
- `final.bmp`：形態學與區域篩選後的二值圖。
- `regions.bmp`：最終區域的紅框與重心。
- `skeleton.bmp`：加分題骨架圖。

面積（像素數）、重心、主軸長度（像素）、方向（水平軸逆時針 0–180 度）、剩餘區域數、SAD 與分階段時間都印在終端機，不另存 CSV 或文字結果。`config/` 的參數檔仍保留供程式讀取。
