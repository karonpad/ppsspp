# PPSSPP Extend v1.0.0-rc2 — Release candidate / 正式版候補

本家PPSSPP v2.0.1（267700baf996270cbc17dc8df31d6f817f6a25b2）をベースとする非公式Android拡張版です。

## RC1からの修正

- PSPユーザーバックアップの保存先を選んでも画面が閉じるだけになる不具合を修正（通常・ZIP共通）。Extendの選択コールバックをポップアップの終了処理後に実行し、次の選択画面が破棄されないように変更。
- 同じ選択処理を使用する復元、メモステ／ISOライブラリのコピー・移動、ゲーム起動プロファイル等にも適用。本家の不要なポップアップを閉じる安全対策は維持。
- バックアップのデータ形式や保存先の仕様は変更なし。簡易回帰テスト済み。APKビルド・実機での確認は別途必要です。

## RC1から継承した主な変更

- 本家v2.0.1の描画・早送り・音声・XMB・ファームウェア・Androidの修正を統合。
- 本家の描画切り替え型無制限早送りの上限を0（追加上限なし）〜20000%で設定可能。既定2000%。
- XMBのISO一覧で、現在のPSP環境の有効な共通・ユーザー・メモステISOライブラリを選択可能。ISO/CSO/ZSO/CHD。既存の本家モードも保持。ファイルは移動しません。
- ExtendのNAND/メモステ/PSPユーザー、ゲームコンビ、バックアップ、ステート、速度・描画拡張、ISO/PBP RAMキャッシュを維持する方針で統合。
- 3種類のAPK（NormalDebug、NormalOptimized、NormalOptimizedFullAccess）。バージョンコード130000101。

XMB直接起動は現在のPSP環境を使用し、ゲームコンビの自動切替は行いません。本家の一覧上限150件・検査上限200件を維持。速度・描画の実効上限は端末・互換制限に依存します。旧版データの移行前にバックアップを推奨します。正式安定版ではありません。

---

Unofficial Android release candidate based on PPSSPP v2.0.1. RC2 fixes Extend chained dialogs being dismissed before backup, restore, and other follow-up selections can open. Selection callbacks now run after the previous dialog is removed; upstream orphan-popup cleanup remains intact. Backup formats and destinations are unchanged. A focused regression test passed; full APK build and on-device verification remain pending. Integrates upstream improvements and preserves the Extend customization paths. The XMB can list supported disc images from enabled libraries of the active PSP environment, without copying the original files. Existing upstream list modes remain available. The upstream skip-flip unlimited fast-forward cap is configurable (0 = no additional cap, up to 20000%, default 2000%). XMB launches use the current environment (no automatic combo switching). Three existing Android editions, version code 130000101. Back up data before upgrading; this is a release candidate, not a stable release.

License: GPL-2.0-or-later; bundled components retain their respective licenses. Based on PPSSPP by Henrik Rydgard and contributors. Not affiliated with the official PPSSPP project.
