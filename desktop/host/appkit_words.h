// Ported from nsh crates/nsh-core/src/desktop/menu.json (Apache-2.0, Copyright 2026 Longbridge), changed.
/* The words of the standard menus, for an app that gives no menus of its own. They are those of
 * packages/menus/labels.blood, which has them for the app's own menus: change both together. `%@` is
 * the app's name. The first of each line is the language, as the longest beginning of its tag. */
enum { W_LANGUAGE, W_ABOUT, W_HIDE, W_OTHERS, W_ALL, W_QUIT, W_UNDO, W_REDO, W_CUT, W_COPY, W_PASTE, W_SELECT, W_MINIMIZE, W_ZOOM, W_FULL, W_CLOSE, W_EDIT, W_WINDOW, W_COUNT };
static NSString *const words[][W_COUNT] = {
    {@"en", @"About %@", @"Hide %@", @"Hide Others", @"Show All", @"Quit %@", @"Undo", @"Redo", @"Cut", @"Copy", @"Paste", @"Select All", @"Minimize", @"Zoom", @"Enter Full Screen", @"Close", @"Edit", @"Window"},
    {@"ja", @"%@について", @"%@を非表示", @"ほかを非表示", @"すべてを表示", @"%@を終了", @"取り消す", @"やり直す", @"カット", @"コピー", @"ペースト", @"すべてを選択", @"しまう", @"拡大／縮小", @"フルスクリーンにする", @"閉じる", @"編集", @"ウインドウ"},
    {@"zh", @"关于 %@", @"隐藏 %@", @"隐藏其他", @"显示全部", @"退出 %@", @"撤销", @"重做", @"剪切", @"复制", @"粘贴", @"全选", @"最小化", @"缩放", @"进入全屏幕", @"关闭", @"编辑", @"窗口"},
    {@"zh-Hant", @"關於 %@", @"隱藏 %@", @"隱藏其他", @"顯示全部", @"結束 %@", @"還原", @"重做", @"剪下", @"拷貝", @"貼上", @"全選", @"縮到最小", @"縮放", @"進入全螢幕", @"關閉", @"編輯", @"視窗"},
    {@"ko", @"%@에 관하여", @"%@ 가리기", @"기타 가리기", @"모두 보기", @"%@ 종료", @"실행 취소", @"실행 복귀", @"오려두기", @"복사하기", @"붙여넣기", @"전체 선택", @"최소화", @"확대/축소", @"전체 화면 시작", @"닫기", @"편집", @"윈도우"},
    {@"es", @"Acerca de %@", @"Ocultar %@", @"Ocultar otras apps", @"Mostrar todo", @"Salir de %@", @"Deshacer", @"Rehacer", @"Cortar", @"Copiar", @"Pegar", @"Seleccionar todo", @"Minimizar", @"Zoom", @"Usar pantalla completa", @"Cerrar", @"Edición", @"Ventana"},
    {@"fr", @"À propos de %@", @"Masquer %@", @"Masquer les autres", @"Tout afficher", @"Quitter %@", @"Annuler", @"Rétablir", @"Couper", @"Copier", @"Coller", @"Tout sélectionner", @"Minimiser", @"Réduire/agrandir", @"Activer le mode plein écran", @"Fermer", @"Édition", @"Fenêtre"},
    {@"de", @"Über %@", @"%@ ausblenden", @"Andere ausblenden", @"Alle einblenden", @"%@ beenden", @"Widerrufen", @"Wiederholen", @"Ausschneiden", @"Kopieren", @"Einsetzen", @"Alles auswählen", @"Im Dock ablegen", @"Zoomen", @"Vollbildmodus", @"Schließen", @"Bearbeiten", @"Fenster"},
    {@"pt", @"Sobre %@", @"Ocultar %@", @"Ocultar Outros", @"Mostrar Tudo", @"Encerrar %@", @"Desfazer", @"Refazer", @"Cortar", @"Copiar", @"Colar", @"Selecionar Tudo", @"Minimizar", @"Zoom", @"Entrar em Tela Cheia", @"Fechar", @"Editar", @"Janela"},
    {@"ru", @"О программе %@", @"Скрыть %@", @"Скрыть остальные", @"Показать все", @"Завершить %@", @"Отменить", @"Повторить", @"Вырезать", @"Скопировать", @"Вставить", @"Выбрать все", @"Убрать в Dock", @"Изменить масштаб", @"Перейти в полноэкранный режим", @"Закрыть", @"Правка", @"Окно"},
    {@"it", @"Informazioni su %@", @"Nascondi %@", @"Nascondi altre", @"Mostra tutte", @"Esci da %@", @"Annulla", @"Ripristina", @"Taglia", @"Copia", @"Incolla", @"Seleziona tutto", @"Contrai", @"Zoom", @"Attiva modalità a tutto schermo", @"Chiudi", @"Modifica", @"Finestra"},
};
