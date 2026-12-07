# HW3

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
./build/hw3/hw3
./build/hw3/hw3_opencv
```

一次編譯會同時產生兩個執行檔：

- `hw3`：不使用任何函式庫。BMP 讀寫與 baseline JPEG 解碼（Huffman、IDCT、YCbCr 轉換）、JSON／YAML 讀取、Sobel、remap 全部自行實作，並以 `-static` 連結。
- `hw3_opencv`：影像讀寫、`remap`、`GaussianBlur`、`Sobel` 改用 OpenCV。其餘演算法（魚眼投影、牛頓法、拼接、邊緣分類、投影矩陣）兩邊共用同一份程式。

## 介面

`main.cpp` 為數字選單，也可用參數：`--action panorama|forward|warp|stitch|lines|bonus|all`、`--repeats N`（計時次數，預設 3）、`--set set_A`、`--root PATH`。

| 選單 | 內容 | 輸出（`hw3_img_result/<manual|opencv>/`） |
|---|---|---|
| 1 | Q1 全景展開 | `q1_panorama.bmp`、`q1_panorama_flipped.bmp` |
| 2 | Q2 正向映射（各相機 X、Y 範圍） | `q2_forward_cam*.bmp`、`q2_forward_all.bmp` |
| 3 | Q2 反向映射（四張 warped 圖） | `q2_warp_cam*.bmp` |
| 4 | Q3 拼接並與 reference 比較 | `q3_topview.bmp`、`q3_topview_hardseam.bmp`、`q3_diff_vs_reference.bmp` |
| 5 | Q4 邊緣偵測與停車線標記 | `q4_edges.bmp`、`q4_labeled_topview.bmp`、`q4_labeled_cam*.bmp` |
| 6 | Bonus 投影轉換拼接 | `bonus_undistorted_cam*.bmp`、`bonus_topview.bmp` |
| 7 | 全部執行並印出計時表 | 以上全部 |

## 結構

- `hw3_img/`：輸入影像與校正檔（`stitch.json`、`param.yaml`）。
- `src/`、`include/hw3/`：`jpeg.cpp`、`bmp.cpp`（自製編解碼）、`calib.cpp`、`fisheye.cpp`（投影與牛頓法）、`topview.cpp`（warp 與拼接）、`pipeline.cpp`（Q1～Q3、計時）、`lines.cpp`（Q4）、`bonus.cpp`、`backend_manual.cpp` / `backend_opencv.cpp`。
- 輸入資料夾名稱含連字符 `ﬁ`，程式以 `stitch.json` 是否存在來尋找，不寫死名稱。
