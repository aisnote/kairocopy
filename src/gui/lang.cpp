// lang.cpp — see lang.hpp. The table: { Chinese, English, Japanese }. tools/check_lang.py checks that every Chinese text
// the window shows is here.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <unordered_map>
#include <vector>
#include "gui/lang.hpp"

namespace kc {

Lang g_lang = Lang::Zh;

namespace {
struct Row { const wchar_t *zh, *en, *ja; };

const Row kRows[] = {
    // the window
    {L"kairocopy — 快速拷贝", L"kairocopy — fast copy", L"kairocopy — 高速コピー"},
    {L"选中文件或文件夹：F5 拷贝到另一边，F6 移过去，F8 删除（到回收站）；F3 先分析。Tab 切换左右。",
     L"Select files or folders: F5 copies them to the other side, F6 moves them, F8 deletes (to the Recycle Bin); F3 analyses first. Tab switches sides.",
     L"ファイルやフォルダーを選んで：F5 で反対側へコピー、F6 で移動、F8 で削除（ごみ箱へ）。F3 で先に分析。Tab で左右を切り替え。"},
    {L"F3  分析", L"F3  Analyse", L"F3  分析"},
    {L"F5  拷贝 →", L"F5  Copy →", L"F5  コピー →"},
    {L"← F5  拷贝", L"← F5  Copy", L"← F5  コピー"},
    {L"F6  移动 →", L"F6  Move →", L"F6  移動 →"},
    {L"← F6  移动", L"← F6  Move", L"← F6  移動"},
    {L"F8  删除", L"F8  Delete", L"F8  削除"},
    {L"暂停", L"Pause", L"一時停止"},
    {L"继续", L"Resume", L"再開"},
    {L"停止", L"Stop", L"停止"},
    {L"名称", L"Name", L"名前"},
    {L"大小", L"Size", L"サイズ"},
    {L"修改时间", L"Modified", L"更新日時"},
    {L"<文件夹>", L"<folder>", L"<フォルダー>"},
    {L"[移动]", L"[removable]", L"[リムーバブル]"},
    {L"[网络]", L"[network]", L"[ネットワーク]"},
    {L"[光驱]", L"[CD/DVD]", L"[光学ドライブ]"},
    {L"{1} 可用", L"{1} free", L"空き {1}"},
    {L"已选 {1}", L"Selected: {1}", L"選択中: {1}"},
    {L"{1} 个文件夹", L"{1} folder{s1}", L"フォルダー {1} 個"},
    {L"、", L", ", L"、"},
    {L"，", L", ", L"、"},
    {L"{1} 个文件（{2}）", L"{1} file{s1} ({2})", L"ファイル {1} 個（{2}）"},
    {L"{1} 个文件", L"{1} file{s1}", L"ファイル {1} 個"},
    {L"{1} 项", L"{1} item{s1}", L"{1} 項目"},
    {L"剩余 {1}", L"{1} free", L"空き {1}"},
    {L"打不开 {1}\n{2}", L"Cannot open {1}\n{2}", L"{1} を開けません\n{2}"},
    {L"语言", L"Language", L"言語"},

    // before starting
    {L"先在左边或右边选中要拷贝的文件或文件夹。", L"First select the files or folders to copy, on the left or the right.",
     L"先に左か右で、コピーするファイルやフォルダーを選んでください。"},
    {L"先在左边或右边选中要移动的文件或文件夹。", L"First select the files or folders to move, on the left or the right.",
     L"先に左か右で、移動するファイルやフォルダーを選んでください。"},
    {L"不能拷贝到它自己里面：目标文件夹在要拷贝的文件夹之内。", L"Cannot copy a folder into itself: the target folder is inside the folder to copy.",
     L"フォルダーをそれ自身の中にはコピーできません。コピー先が、コピーするフォルダーの中にあります。"},
    {L"不能移动到它自己里面：目标文件夹在要移动的文件夹之内。", L"Cannot move a folder into itself: the target folder is inside the folder to move.",
     L"フォルダーをそれ自身の中には移動できません。移動先が、移動するフォルダーの中にあります。"},
    {L"两边是同一个文件夹。", L"Both sides show the same folder.", L"左右が同じフォルダーです。"},
    {L"不能移动：{1}", L"Cannot move: {1}", L"移動できません: {1}"},
    {L"目标空间不够：要拷 {1}，只剩 {2}", L"Not enough room at the target: {1} to copy, {2} free",
     L"コピー先の空き容量が足りません。コピーする量 {1}、空き {2}"},

    // the plan
    {L"共 {1} 个文件，{2}", L"{1} file{s1} in all, {2}", L"合計 {1} 個のファイル、{2}"},
    {L"要拷贝：{1} 个，{2}", L"To copy: {1}, {2}", L"コピーするもの: {1} 個、{2}"},
    {L"新的 {1}", L"new {1}", L"新規 {1}"},
    {L"源文件更新的 {1}", L"newer at the source {1}", L"コピー元のほうが新しい {1}"},
    {L"目标里没拷完的 {1}", L"unfinished at the target {1}", L"コピー先で途中のもの {1}"},
    {L"（{1}）", L" ({1})", L"（{1}）"},
    {L"已在目标里、完全相同：{1} 个，{2}", L"Already at the target, the same: {1}, {2}", L"コピー先にあり、まったく同じ: {1} 個、{2}"},
    {L"已在目标里、内容相同但时间不同：{1} 个（{2}）", L"Already at the target, same content but another time: {1} ({2})",
     L"コピー先にあり、内容は同じで日時だけ違う: {1} 個（{2}）"},
    {L"不拷", L"not copied", L"コピーしない"},
    {L"，把目标的时间改成和源一致", L"; the target's time set to the source's", L"、コピー先の日時をコピー元に合わせる"},
    {L"；其中 {1} 个大文件是抽查的，时间不改", L"; {1} large file{s1} checked in samples only: their time is not changed",
     L"。うち大きなファイル {1} 個は抜き取り確認のため、日時は変えない"},
    {L"目标里的不一样（冲突）：{1} 个，开始拷贝后选择怎么处理", L"Different at the target (conflicts): {1}; you choose what to do when the copy starts",
     L"コピー先のものが違う（競合）: {1} 個。コピー開始時に扱いを選びます"},
    {L"只在目标里有：{1} 个（不动）", L"Only at the target: {1} (left alone)", L"コピー先にだけある: {1} 個（そのまま）"},
    {L"核对了 {1} 个文件的内容（读了 {2}{3}）", L"Compared the content of {1} file{s1} ({2} read{3})", L"{1} 個のファイルの内容を照合（{2} 読み込み{3}）"},
    {L"，其中 {1} 个大文件是抽查", L"; {1} large file{s1} in samples", L"、うち大きなファイル {1} 個は抜き取り"},
    {L"，完整核对", L", in full", L"、全体を照合"},
    {L"上次没拷完留下的 .kcpart 半成品：{1} 个（拷贝时清理）", L"Unfinished .kcpart files of an earlier copy: {1} (removed when copying)",
     L"前回の途中の .kcpart ファイル: {1} 個（コピー時に削除）"},
    {L"只在云端（OneDrive 等），不下载：{1} 个", L"Only in the cloud (OneDrive ...), not downloaded: {1}",
     L"クラウドにのみある（OneDrive など）、ダウンロードしない: {1} 個"},
    {L"跳过的系统、程序、缓存文件夹：{1} 个", L"System, program and cache folders skipped: {1}", L"スキップしたシステム・プログラム・キャッシュのフォルダー: {1} 個"},
    {L"读不了或核对不了的：{1} 个", L"Could not be read or compared: {1}", L"読めない、または照合できないもの: {1} 個"},
    {L"目标剩余空间：{1}", L"Free at the target: {1}", L"コピー先の空き容量: {1}"},
    {L"（机械硬盘）", L" (hard disk)", L"（HDD）"},
    {L"（固态）", L" (SSD)", L"（SSD）"},
    {L"按类别（全部 / 要拷贝）：", L"By category (all / to copy):", L"種類別（すべて / コピーするもの）:"},
    {L"{1}：{2} 个 {3}  /  {4} 个 {5}", L"{1}: {2}, {3}  /  {4}, {5}", L"{1}: {2} 個 {3}  /  {4} 個 {5}"},
    {L"冲突：{1}", L"Conflict: {1}", L"競合: {1}"},
    {L"读不了：{1}（{2}）", L"Cannot read: {1} ({2})", L"読めません: {1}（{2}）"},
    {L"照片", L"Photos", L"写真"},
    {L"视频", L"Videos", L"動画"},
    {L"音乐", L"Music", L"音楽"},
    {L"文档", L"Documents", L"文書"},
    {L"邮件", L"Mail", L"メール"},
    {L"聊天记录", L"Chats", L"チャット履歴"},
    {L"代码", L"Code", L"コード"},
    {L"设计稿", L"Designs", L"デザイン"},
    {L"压缩包", L"Archives", L"圧縮ファイル"},
    {L"其他", L"Other", L"その他"},

    // the plan of a move
    {L"移过去：{1} 个，{2}（同一个盘：直接移，不用拷）", L"To move: {1}, {2} (on the same drive: moved directly, nothing copied)",
     L"移動するもの: {1} 個、{2}（同じドライブ: コピーせずそのまま移動）"},
    {L"拷过去：{1} 个，{2}（每个拷完读回来校验，一致了才删掉源文件）",
     L"To copy across: {1}, {2} (each one read back and checked; only then is the original deleted)",
     L"コピーするもの: {1} 個、{2}（1 個ずつ読み戻して照合し、一致してから元のファイルを削除）"},
    {L"  其中目标里没拷完的 {1} 个：重新拷", L"  of which unfinished at the target: {1} (copied again)", L"  うちコピー先で途中のもの {1} 個: コピーし直す"},
    {L"已在目标里：{1} 个，{2}（两边都整个读一遍比对，一样才删掉源文件）",
     L"Already at the target: {1}, {2} (both read in full and compared; the original is deleted only when they are the same)",
     L"コピー先にあるもの: {1} 個、{2}（両方を全部読んで照合し、同じなら元のファイルを削除）"},
    {L"目标里的不一样（冲突）：{1} 个，开始后选择怎么处理；不动的话源文件留着",
     L"Different at the target (conflicts): {1}; you choose what to do when it starts; left alone, the originals stay",
     L"コピー先のものが違う（競合）: {1} 個。開始時に扱いを選びます。そのままにすると元のファイルは残ります"},
    {L"选“只移重要的”时，其他文件留在原处", L"With \"only what matters\", the other files stay where they are",
     L"「大事なものだけ移動」を選ぶと、ほかのファイルは元の場所に残ります"},
    {L"只在云端（OneDrive 等），留在原处：{1} 个", L"Only in the cloud (OneDrive ...), they stay: {1}", L"クラウドにのみある（OneDrive など）、元の場所に残る: {1} 個"},
    {L"读不了或核对不了的，留在原处：{1} 个", L"Could not be read or compared, they stay: {1}", L"読めない・照合できないもの、元の場所に残る: {1} 個"},
    {L"移空了的文件夹会删掉；还有文件留下的文件夹保留。", L"Folders left empty are deleted; folders where files remain are kept.",
     L"空になったフォルダーは削除し、ファイルが残るフォルダーは残します。"},
    {L"同一个盘，不占更多空间。", L"The same drive: no more room needed.", L"同じドライブなので、空き容量は増えません。"},

    // the confirmation
    {L"分析完：{1} 个文件，{2}，要拷贝 {3} 个（{4}），用时 {5} 秒", L"Analysed: {1} file{s1}, {2}; {3} to copy ({4}); {5} s",
     L"分析完了: ファイル {1} 個、{2}。コピーするもの {3} 個（{4}）。{5} 秒"},
    {L"分析完：{1} 个文件，{2}，要移动 {3} 个（{4}），用时 {5} 秒", L"Analysed: {1} file{s1}, {2}; {3} to move ({4}); {5} s",
     L"分析完了: ファイル {1} 個、{2}。移動するもの {3} 個（{4}）。{5} 秒"},
    {L"分析已停止", L"Analysis stopped", L"分析を停止しました"},
    {L"没有要拷贝的：都已经在目标里了", L"Nothing to copy: it is all at the target already", L"コピーするものはありません。すべてコピー先にあります"},
    {L"没有要移动的", L"Nothing to move", L"移動するものはありません"},
    {L"没有要拷贝的", L"Nothing to copy", L"コピーするものはありません"},
    {L"全部拷贝（{1} 个，{2}）", L"Copy everything ({1}, {2})", L"すべてコピー（{1} 個、{2}）"},
    {L"全部移动（{1} 个，{2}）", L"Move everything ({1}, {2})", L"すべて移動（{1} 個、{2}）"},
    {L"只拷重要的：照片、视频、音乐、文档、邮件、聊天记录、代码、设计稿、压缩包（{1} 个，{2}）",
     L"Only what matters: photos, videos, music, documents, mail, chats, code, designs, archives ({1}, {2})",
     L"大事なものだけコピー: 写真・動画・音楽・文書・メール・チャット履歴・コード・デザイン・圧縮ファイル（{1} 個、{2}）"},
    {L"只移重要的：照片、视频、音乐、文档、邮件、聊天记录、代码、设计稿、压缩包（{1} 个，{2}）",
     L"Only what matters: photos, videos, music, documents, mail, chats, code, designs, archives ({1}, {2})",
     L"大事なものだけ移動: 写真・動画・音楽・文書・メール・チャット履歴・コード・デザイン・圧縮ファイル（{1} 個、{2}）"},
    {L"开始拷贝", L"Start copying", L"コピー開始"},
    {L"开始移动", L"Start moving", L"移動開始"},
    {L"完整核对", L"Compare in full", L"全体を照合"},
    {L"取消", L"Cancel", L"キャンセル"},
    {L"拷贝到 {1}", L"Copy to {1}", L"{1} へコピー"},
    {L"移动到 {1}", L"Move to {1}", L"{1} へ移動"},
    {L"按类别看", L"By category", L"種類別に見る"},
    {L"拷完后逐个读回来校验（更慢，更放心）", L"Read each file back and check it after copying (slower, safer)",
     L"コピー後に 1 個ずつ読み戻して照合する（遅いが安心）"},

    // conflicts
    {L"……共 {1} 个", L"... {1} in all", L"……全部で {1} 個"},
    {L"……共 {1} 项", L"... {1} items in all", L"……全部で {1} 項目"},
    {L"目标里有 {1} 个同名文件和源文件不一样", L"Same name at the target, different content: {1} file{s1}",
     L"コピー先に、コピー元と内容の違う同名ファイルが {1} 個あります"},
    {L"不动目标里的（推荐）\n保留目标里的版本，拷完后列在清单里", L"Leave the target's alone (recommended)\nKeep the target's version; listed after the copy",
     L"コピー先のものはそのまま（おすすめ）\nコピー先の版を残し、コピー後に一覧で表示"},
    {L"不动目标里的（推荐）\n保留目标里的版本，源文件也留着，完了列在清单里",
     L"Leave the target's alone (recommended)\nKeep the target's version and the original too; listed at the end",
     L"コピー先のものはそのまま（おすすめ）\nコピー先の版も元のファイルも残し、最後に一覧で表示"},
    {L"用源文件覆盖\n目标里的版本会被替换", L"Replace them with the source's\nThe target's versions are overwritten",
     L"コピー元で上書き\nコピー先の版は置き換えられます"},
    {L"两个都保留\n源文件另存为“名字（来自源）.扩展名”", L"Keep both\nThe source's is saved as \"name (from source).ext\"",
     L"両方残す\nコピー元のものを「名前（コピー元）.拡張子」として保存"},
    {L"{1}（来自源{2}）{3}", L"{1} (from source{2}){3}", L"{1}（コピー元{2}）{3}"},
    {L"可能是别的软件拷过来之后又被改过，或者本来就是另一个文件。", L"They may have been changed after another program copied them, or be other files altogether.",
     L"別のソフトでコピーした後に変更されたか、もともと別のファイルかもしれません。"},
    {L"看是哪些", L"Show which", L"どれか見る"},

    // an unfinished run
    {L"上次的拷贝没有完成", L"The last copy did not finish", L"前回のコピーは完了していません"},
    {L"上次的移动没有完成", L"The last move did not finish", L"前回の移動は完了していません"},
    {L"从：", L"From:", L"元:"},
    {L"到：", L"To:", L"先:"},
    {L"开始于 {1}，当时已拷 {2} / {3} 个文件。\n继续的话会重新分析，只拷还没拷完的。",
     L"Started {1}; {2} of {3} files were copied.\nGoing on analyses again and copies only what is left.",
     L"開始 {1}、その時点で {3} 個中 {2} 個をコピー済み。\n続けると分析し直し、残りだけをコピーします。"},
    {L"开始于 {1}，当时已移 {2} / {3} 个文件。\n继续的话会重新分析，只移还留在原处的。",
     L"Started {1}; {2} of {3} files were moved.\nGoing on analyses again and moves only what is still at the source.",
     L"開始 {1}、その時点で {3} 個中 {2} 個を移動済み。\n続けると分析し直し、元の場所に残っているものだけを移動します。"},
    {L"继续拷贝", L"Go on copying", L"コピーを続ける"},
    {L"继续移动", L"Go on moving", L"移動を続ける"},
    {L"以后再说", L"Later", L"後で"},
    {L"不再提示", L"Don't ask again", L"今後は表示しない"},

    // the report
    {L"目标空间满了，已停止", L"The target is full: stopped", L"コピー先がいっぱいになったため停止しました"},
    {L"已停止（移过去的源文件已删掉，没移的还在原处；再按 F6 接着移）",
     L"Stopped (what was moved is gone from the source, the rest is still there; F6 again goes on)",
     L"停止しました（移動済みのものは元から削除済み、残りは元の場所にあります。もう一度 F6 で続きを移動）"},
    {L"移完了，有些文件没移成", L"Moved, but some files were not", L"移動しました。移動できなかったファイルがあります"},
    {L"移完了", L"Moved", L"移動しました"},
    {L"已停止（已拷完的都保留，再按 F5 接着拷）", L"Stopped (what was copied is kept; F5 again goes on)",
     L"停止しました（コピー済みのものは残ります。もう一度 F5 で続きをコピー）"},
    {L"拷完了，有些文件没拷成", L"Copied, but some files were not", L"コピーしました。コピーできなかったファイルがあります"},
    {L"拷完了", L"Copied", L"コピーしました"},
    {L"{1} 分 {2} 秒", L"{1} min {2} s", L"{1} 分 {2} 秒"},
    {L"{1} 小时 {2} 分", L"{1} h {2} min", L"{1} 時間 {2} 分"},
    {L"移过去 {1} 个文件，用时 {2}", L"Moved {1} file{s1} in {2}", L"ファイル {1} 個を移動、{2}"},
    {L"  同一个盘，直接移的：{1} 个", L"  on the same drive, moved directly: {1}", L"  同じドライブでそのまま移動: {1} 個"},
    {L"  拷过去、读回来校验过的：{1} 个，{2}，删掉了源文件", L"  copied across, read back and checked: {1}, {2}; the originals deleted",
     L"  コピーして読み戻し照合済み: {1} 個、{2}。元のファイルは削除"},
    {L"  已在目标里、比对一样，只删掉源文件的：{1} 个", L"  already at the target and the same, only the original deleted: {1}",
     L"  コピー先にあり照合して同じだったため、元を削除しただけ: {1} 個"},
    {L"移空了、删掉的文件夹：{1} 个", L"Folders left empty and deleted: {1}", L"空になって削除したフォルダー: {1} 個"},
    {L"没移成：{1} 个（其中被别的程序占用 {2} 个）", L"Not moved: {1} ({2} in use by another program)",
     L"移動できなかった: {1} 個（うち別のプログラムが使用中 {2} 個）"},
    {L"拷贝了 {1} 个文件，{2}，用时 {3}（平均 {4} MB/s）", L"Copied {1} file{s1}, {2}, in {3} ({4} MB/s on average)",
     L"ファイル {1} 個、{2} をコピー、{3}（平均 {4} MB/s）"},
    {L"没拷成：{1} 个（其中被别的程序占用 {2} 个）", L"Not copied: {1} ({2} in use by another program)",
     L"コピーできなかった: {1} 個（うち別のプログラムが使用中 {2} 個）"},
    {L"目标里同名、同大小、同时间，内容却不一样的 {1} 个：源文件留着（见详情）",
     L"{1} at the target with the same name, size and time but another content: the originals are kept (see details)",
     L"コピー先に名前・サイズ・日時が同じで内容の違うものが {1} 個: 元のファイルは残しました（詳細を参照）"},
    {L"已在目标里、内容相同的 {1} 个：时间改成和源一致", L"{1} already at the target with the same content: their time set to the source's",
     L"コピー先に同じ内容で既にあるもの {1} 個: 日時をコピー元に合わせました"},
    {L"清理了上次留下的半成品 {1} 个", L"Removed {1} unfinished file{s1} of an earlier copy", L"前回の途中のファイル {1} 個を削除しました"},
    {L"目标里不一样、没有动的 {1} 个，源文件也留着（见详情）", L"{1} different at the target, left alone, the originals kept too (see details)",
     L"コピー先で内容が違うためそのままにしたもの {1} 個、元のファイルも残しています（詳細を参照）"},
    {L"目标里不一样、没有动的 {1} 个（见详情）", L"{1} different at the target, left alone (see details)",
     L"コピー先で内容が違うためそのままにしたもの {1} 個（詳細を参照）"},
    {L"没动（目标里不一样）：{1}", L"Left alone (different at the target): {1}", L"そのまま（コピー先で内容が違う）: {1}"},
    {L"{1}：{2}", L"{1}: {2}", L"{1}: {2}"},
    {L"拷贝记录：{1}", L"Copy record: {1}", L"コピーの記録: {1}"},
    {L"{1}：{2} 个文件", L"{1}: {2} file{s2}", L"{1}: ファイル {2} 個"},
    {L"{1}：{2} 个文件，{3}", L"{1}: {2} file{s2}, {3}", L"{1}: ファイル {2} 個、{3}"},
    {L"详情", L"Details", L"詳細"},

    // delete
    {L"{1} 个文件夹（连同里面的所有东西）", L"{1} folder{s1} (with all they hold)", L"フォルダー {1} 個（中身もすべて）"},
    {L"永久删除 {1}？", L"Delete {1} for good?", L"{1} を完全に削除しますか？"},
    {L"把 {1} 移到回收站？", L"Move {1} to the Recycle Bin?", L"{1} をごみ箱に移動しますか？"},
    {L"删掉后不能恢复。", L"It cannot be brought back.", L"削除すると元に戻せません。"},
    {L"这个盘（U 盘、网络盘）没有回收站：删掉后不能恢复。", L"This drive (a USB stick, a network drive) has no Recycle Bin: it cannot be brought back.",
     L"このドライブ（USB メモリー、ネットワークドライブ）にはごみ箱がありません。削除すると元に戻せません。"},
    {L"可以在回收站里找回来。", L"It can be brought back from the Recycle Bin.", L"ごみ箱から元に戻せます。"},
    {L"永久删除", L"Delete for good", L"完全に削除"},
    {L"移到回收站", L"Move to the Recycle Bin", L"ごみ箱へ移動"},
    {L"没有删完：{1}", L"Not everything was deleted: {1}", L"すべては削除できませんでした: {1}"},

    // progress
    {L"核对目标里已有的文件：{1} / {2}", L"Comparing the files already at the target: {1} / {2}", L"コピー先にあるファイルを照合中: {1} / {2}"},
    {L"分析中：{1} 个文件，{2}   {3}", L"Analysing: {1} file{s1}, {2}   {3}", L"分析中: ファイル {1} 個、{2}   {3}"},
    {L"【已暂停】 ", L"[paused] ", L"【一時停止中】 "},
    {L"总进度 {1}%   {2} / {3} 个文件   {4} / {5}   {6} MB/s   剩余 {7}", L"{1}%   {2} / {3} files   {4} / {5}   {6} MB/s   {7} left",
     L"全体 {1}%   ファイル {2} / {3} 個   {4} / {5}   {6} MB/s   残り {7}"},
    {L"   没拷成 {1}", L"   not copied {1}", L"   コピーできず {1}"},
    {L"   没移成 {1}", L"   not moved {1}", L"   移動できず {1}"},
    {L"当前：{1}   {2} / {3}", L"Now: {1}   {2} / {3}", L"処理中: {1}   {2} / {3}"},

    // closing
    {L"正在拷贝。停止并退出吗？已经拷完的会保留，下次按 F5 接着拷。", L"Copying. Stop and quit? What is copied is kept; F5 next time goes on.",
     L"コピー中です。停止して終了しますか？コピー済みのものは残り、次回 F5 で続きをコピーできます。"},
    {L"正在移动。停止并退出吗？移过去的会保留，下次按 F6 接着移。", L"Moving. Stop and quit? What is moved stays moved; F6 next time goes on.",
     L"移動中です。停止して終了しますか？移動済みのものはそのままで、次回 F6 で続きを移動できます。"},
};

std::unordered_map<std::wstring, const Row*>& table() {
    static std::unordered_map<std::wstring, const Row*> t = [] {
        std::unordered_map<std::wstring, const Row*> m;
        for (const Row& r : kRows) m[r.zh] = &r;
        return m;
    }();
    return t;
}
}  // namespace

Lang lang_of_system() {
    const LANGID id = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(id) == LANG_CHINESE) return Lang::Zh;
    if (PRIMARYLANGID(id) == LANG_JAPANESE) return Lang::Ja;
    return Lang::En;
}
const wchar_t* lang_code(Lang l) { return l == Lang::En ? L"en" : l == Lang::Ja ? L"ja" : L"zh"; }
bool lang_from_code(const std::wstring& code, Lang& l) {
    if (code == L"zh") l = Lang::Zh; else if (code == L"en") l = Lang::En; else if (code == L"ja") l = Lang::Ja; else return false;
    return true;
}

std::wstring T(const wchar_t* zh) { return T(zh, {}); }

std::wstring T(const wchar_t* zh, std::initializer_list<std::wstring> args) {
    std::wstring s = zh;
    if (g_lang != Lang::Zh) {
        auto it = table().find(zh);
        if (it != table().end()) s = g_lang == Lang::En ? it->second->en : it->second->ja;
    }
    const std::vector<std::wstring> a(args);
    std::wstring out;
    out.reserve(s.size() + 32);
    for (size_t i = 0; i < s.size(); i++) {
        // {1}..{9}: the argument; {s1}..{s9}: "s" unless that argument is "1"
        if (s[i] == L'{' && i + 2 < s.size() && s[i + 2] == L'}' && s[i + 1] >= L'1' && s[i + 1] <= L'9') {
            const size_t k = size_t(s[i + 1] - L'1');
            if (k < a.size()) out += a[k];
            i += 2;
            continue;
        }
        if (s[i] == L'{' && i + 3 < s.size() && s[i + 1] == L's' && s[i + 3] == L'}' && s[i + 2] >= L'1' && s[i + 2] <= L'9') {
            const size_t k = size_t(s[i + 2] - L'1');
            if (k < a.size() && a[k] != L"1") out += L's';
            i += 3;
            continue;
        }
        out += s[i];
    }
    return out;
}

}  // namespace kc
