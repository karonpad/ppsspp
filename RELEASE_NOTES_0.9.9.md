# PPSSPP Extend v0.9.9 — Preview / プレビュー版

本家PPSSPP v2.0を土台にした非公式Android拡張版です。v0.9.8の後継プレビューです。

## 新機能

- Android用ISOメモリキャッシュ：無効（既定）、バックグラウンドで全体読み込み、起動前に全体読み込み、リモートISOのみ起動前読み込み。
- 容量上限：Auto、512 MiB、1/2/4/8 GiB。空きRAMに応じてさらに制限し、メモリ不足・取得不能・読み込み失敗時は通常読み込みを使用。
- 起動前の進捗・読み込み速度・残り時間の概算と中止ボタン、バックグラウンドのOSD進捗。
- 通常のISO起動・起動時のXMBマウントに適用。稼働中のUMD挿入・交換はバックグラウンド方式。圧縮ディスクは通常、圧縮ファイルの状態でキャッシュ。
- 元ファイルは変更しません。ローダーの終了・交換時にRAMを解放します。

設定 → システム → エミュレーション → ISOメモリキャッシュ。次回起動・ディスク挿入時に適用されます。RAM不足によるOSの強制終了を完全に防げるわけではありません。ゲーム・端末・形式によって効果は異なります。中止は処理中の読み込み完了まで待つ場合があります。

NormalDebug / NormalOptimized / NormalOptimizedFullAccessの3種類。各エディションの保存ルートを分離し、重要なデータを別ストレージへバックアップしてください。既存バックアップ形式は変更していません。

---

An unofficial Android preview fork based on PPSSPP v2.0.

New opt-in Android ISO RAM cache: sequential background fill, boot preload, or remote-only preload. Memory caps: Auto, 512 MiB, 1/2/4/8 GiB, further limited by available RAM and process architecture. Falls back to normal reads on insufficient memory, cancellation, or read failure. Boot progress includes read size, speed, estimated time and a skip-cache button. Live UMD insertion and replacement use background fill. Source files remain unchanged. Performance depends on the device, image and workload; memory pressure can still cause Android to kill the process.

Three Android editions: NormalDebug, NormalOptimized and NormalOptimizedFullAccess. Use separate storage roots and back up important data. Existing backup formats are unchanged.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.
