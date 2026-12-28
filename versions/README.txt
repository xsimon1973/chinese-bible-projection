中文圣经投影 - 扩展圣经版本说明
====================================

程序启动时会自动加载：
  1. 程序目录下的 cuvs.db（和合本，原软件自带）
  2. 本 versions 文件夹下的所有 *.db 文件

当前随程序附带的 extra.db 包含以下版本：

  [WCB] 世界中文圣经
        语言：中文    授权：公有领域（Public Domain）
        来源：https://ebible.org/details.php?id=cmnswcb
        说明：全本圣经（66 卷）。

  [CUNPS] 和合本（新标点）
        语言：中文    授权：公有领域（Public Domain）
        来源：https://ebible.org/details.php?id=cmn-cu89s
        说明：全本圣经（66 卷），和合本文字配新式标点。

  [KJV] KJV（英王钦定本，King James Version）
        语言：英文    授权：公有领域（Public Domain，英国以外）
        来源：https://ebible.org/details.php?id=eng-kjv
        说明：全本圣经（66 卷，未收录次经）；已去除段首的 ¶ 排版标记。

  [WEB] WEB（世界英语圣经，World English Bible）
        语言：英文    授权：公有领域（Public Domain）
        来源：https://ebible.org/details.php?id=eng-web
        说明：全本圣经（66 卷，未收录次经）。"World English Bible" 是 eBible.org 的商标。

  [ASV] ASV（美国标准版，American Standard Version 1901）
        语言：英文    授权：公有领域（Public Domain）
        来源：https://ebible.org/details.php?id=eng-asv
        说明：全本圣经（66 卷）。

未附带的现代中文译本（如新译本、思高本、现代中文译本、和合本修订版等）
和现代英文译本（如 NIV、ESV、NASB 等）均受版权保护，需要获得版权方授权
后才能使用。如果你已合法获得这些译本的文本，可以按下述格式自行制作 .db
文件放入本文件夹，程序会自动识别。

自定义版本数据库格式（SQLite 3）：
  version 表（可选）：code, name, license, lang
      lang 为 en 时，投影标题使用英文书卷名；中文版本可留空或填 zh。
  book    表（可省略，省略时沿用和合本的书卷表）：
      id, clong, cshort, elong, eshort, pylong, pyshort
  verse   表：
      bookid, chapterid, verseid, content, version
      其中 bookid 为 1-66（创世记为 1，启示录为 66），
      content 为 UTF-8 经文文本，version 为版本代码（对应 version.code）。

放入后重启程序，顶部「版本」下拉框即可选择新版本。
