# PPSSPP Extend v1.0.0-rc1 — Release candidate / 正式版候補

本家PPSSPP v2.0.1（267700baf996270cbc17dc8df31d6f817f6a25b2）をベースとする非公式Android拡張版です。

- 本家v2.0.1の描画・早送り・音声・XMB・ファームウェア・Androidの修正を統合。
- 本家の描画切り替え型無制限早送りの上限を0（追加上限なし）〜20000%で設定可能。既定2000%。
- XMBのISO一覧で、現在のPSP環境の有効な共通・ユーザー・メモステISOライブラリを選択可能。ISO/CSO/ZSO/CHD。既存の本家モードも保持。ファイルは移動しません。
- ExtendのNAND/メモステ/PSPユーザー、ゲームコンビ、バックアップ、ステート、速度・描画拡張、ISO/PBP RAMキャッシュを維持する方針で統合。
- 3種類のAPK（NormalDebug、NormalOptimized、NormalOptimizedFullAccess）。バージョンコード130000100。

XMB直接起動は現在のPSP環境を使用し、ゲームコンビの自動切替は行いません。本家の一覧上限150件・検査上限200件を維持。速度・描画の実効上限は端末・互換制限に依存します。旧版データの移行前にバックアップを推奨します。正式安定版ではありません。

---

Unofficial Android release candidate based on PPSSPP v2.0.1. Integrates upstream improvements and preserves the Extend customization paths. The XMB can list supported disc images from enabled libraries of the active PSP environment, without copying the original files. Existing upstream list modes remain available. The upstream skip-flip unlimited fast-forward cap is configurable (0 = no additional cap, up to 20000%, default 2000%). XMB launches use the current environment (no automatic combo switching). Three existing Android editions, version code 130000100. Back up data before upgrading; this is a release candidate, not a stable release.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.
