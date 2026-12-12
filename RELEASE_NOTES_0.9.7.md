# PPSSPP Extend v0.9.7 — Preview / プレビュー版

本家PPSSPP v2.0を土台にした非公式Android拡張版です。v0.9.6の後継プレビューです。

## v0.9.7の新機能

- 仮想CPUクロック：最大1500MHz。
- 代替速度1・2：最大2000%、1%刻み。アナログ代替速度も1–2000%。
- 描画解像度：Auto / 1–16x（11x以上はGPUの上限に応じて制限）。
- フレームスキップ：Off / 1–10。
- 連射間隔：1–60フレーム。タッチボタンサイズ・間隔：0.25–4.0倍。自動非表示：最大3600秒。
- CWCheat更新間隔：1–5000ms。
- ZIPバックアップ・復元の完了画面に実ZIPサイズ、選択データの圧縮前／展開済みサイズ、容量比、容量削減率を表示。累計処理容量と区別します。

既定値・Auto・Unlimited・Disabled等の従来仕様を保持。描画の高倍率、CPUクロック、代替速度などは実験的な設定です。GPU・メモリ・ホスト性能・互換制限により設定通りに動作しない場合があります。音量増幅は音割れを起こす場合があります。復元は新規フォルダのみ。既存データの上書きや自動切替は行いません。事前に重要データを別ストレージへバックアップしてください。

| ビルド | 用途 | 全ファイルアクセス |
| --- | --- | --- |
| NormalDebug | 開発・検証 | 任意 |
| NormalOptimized | 一般利用 | なし |
| NormalOptimizedFullAccess | 最適化・ストレージ管理 | 任意 |

各エディションと本家・旧版は別々の保存ルートを使ってください。従来のExtend V1/V2バックアップ形式を維持しています。

---

An unofficial Android preview fork based on PPSSPP v2.0.

New: virtual CPU clock up to 1500 MHz; alternative speed up to 2000% with 1% setting increments; rendering resolution up to 16x (GPU-dependent guard for 11x and higher); frame skipping up to 10; rapid-fire interval up to 60 frames; touch size/spacing 0.25–4x; auto-hide up to 3600 seconds; CWCheat refresh interval up to 5000ms. Defaults and existing sentinel values are retained. High settings are experimental and may exceed GPU/memory/host limits. ZIP completion reports actual archive size, uncompressed or verified extracted data size, ratio and space saved separately from cumulative I/O. The existing backup format is unchanged.

Android editions: NormalDebug (development, optional full-file access), NormalOptimized (general use), NormalOptimizedFullAccess (optimized, optional full-file access). Use independent storage roots and back up valuable data separately. Restore into a new folder only; no overwrite or automatic activation.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.
