// Ported from nsh crates/nsh-platform-macos/src/access/table.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
/* Tables as VoiceOver goes through them: rows, columns, cells and headers. All of it is read from the
 * roles in the tree when somebody asks, so it follows whatever the app does. An app that has only the
 * rows in view says with `position` and `count` which they are of how many, and rows and cells are
 * counted by that. What stands before those and says nothing, such as the row of headers or a cell with the row's
 * number, comes first and moves the others on. */
#import "appkit_host.h"

static BOOL is_table(BNView *v) { return v->access.role == BN_ROLE_TABLE || v->access.role == BN_ROLE_GRID; }
static BOOL is_row(BNView *v) { return v->access.role == BN_ROLE_ROW; }
static BOOL is_header(BNView *v) { return v->access.role == BN_ROLE_COLUMN_HEADER; }
static BOOL is_cell(BNView *v) { return v->access.role == BN_ROLE_CELL || v->access.role == BN_ROLE_ROW_HEADER || is_header(v); }
static BOOL is_part(BNView *v) { return is_table(v) || is_row(v) || is_cell(v); }

/* What of a kind is in `v`, through groups and boxes, but not in another table or cell. */
static void collect(BNView *v, BOOL (*wanted)(BNView *), NSMutableArray<BNView *> *out) {
    for (BNView *c in bn_children(v)) {
        if (c.isHidden || c->access.hidden) continue;
        if (wanted(c)) [out addObject:c];
        else if (!is_part(c) && !c->access.one) collect(c, wanted, out);
    }
}
static NSArray<BNView *> *rows_of(BNView *table) { NSMutableArray *out = [NSMutableArray array]; collect(table, is_row, out); return out; }
static NSArray<BNView *> *cells_of(BNView *row) { NSMutableArray *out = [NSMutableArray array]; collect(row, is_cell, out); return out; }

static BNView *around(BNView *v, BOOL (*wanted)(BNView *)) {
    for (v = bn_parent(v); v; v = bn_parent(v)) {
        if (wanted(v)) return v;
        if (is_part(v)) return nil;
    }
    return nil;
}

/* How many come before the first that says which one it is, or 0 if none says so. */
static NSUInteger ahead_in(NSArray<BNView *> *all) {
    for (NSUInteger i = 0; i < all.count; i++) if (all[i]->access.position) return i;
    return 0;
}
/* The same for the cells of a table: what its rows have in front, which that of the headers may lack. */
static NSUInteger ahead_in_rows(BNView *table) {
    NSUInteger n = 0;
    for (BNView *row in rows_of(table)) {
        NSArray<BNView *> *cells = cells_of(row);
        if (cells.count && !is_header(cells.firstObject)) n = MAX(n, ahead_in(cells));
    }
    return n;
}

/* Where a view is among those like it, from 0. A header over several others is nowhere. */
static NSUInteger place_of(BNView *v, NSArray<BNView *> *among, NSUInteger ahead) {
    if (v->access.position) return v->access.position - 1 + ahead;
    NSUInteger i = [among indexOfObjectIdenticalTo:v];
    for (BNView *one in among) if (one->access.position && (i >= ahead || is_header(v))) return NSNotFound;
    return i;
}

static NSUInteger count_of(NSArray<BNView *> *all, NSUInteger ahead) {
    NSUInteger n = 0;
    for (BNView *v in all) {
        NSUInteger at = place_of(v, all, ahead);
        n = MAX(n, MAX(v->access.count ? v->access.count + ahead : 0, at == NSNotFound ? 0 : at + 1));
    }
    return n;
}

static BNView *at_place(NSArray<BNView *> *all, NSInteger place, NSUInteger ahead) {
    if (place < 0) return nil;
    for (BNView *v in all) if (place_of(v, all, ahead) == (NSUInteger)place) return v;
    return nil;
}

static NSUInteger columns_of(BNView *table) {
    NSUInteger n = 0, ahead = ahead_in_rows(table);
    for (BNView *row in rows_of(table)) n = MAX(n, count_of(cells_of(row), ahead));
    return n;
}

/* The headers of a column, or of all with -1. */
static NSArray *headers_of(BNView *table, NSInteger column) {
    NSMutableArray *out = [NSMutableArray array];
    NSUInteger ahead = ahead_in_rows(table);
    for (BNView *row in rows_of(table)) {
        NSArray<BNView *> *cells = cells_of(row);
        for (BNView *c in cells) if (is_header(c) && (column < 0 || place_of(c, cells, ahead) == (NSUInteger)column)) [out addObject:c];
    }
    return out;
}

static BOOL shows(BNView *v) { NSRect r = bn_on_stage(v); return !NSIsEmptyRect(NSIntersectionRect(r, bn_stage.bounds)) && !NSIsEmptyRect(v.visibleRect); }

static NSArray *those(NSArray *all, BOOL (^wanted)(id one)) {
    NSMutableArray *out = [NSMutableArray array];
    for (id one in all) if (wanted(one)) [out addObject:one];
    return out;
}
static NSArray<BNView *> *shown_of(NSArray<BNView *> *all) { return those(all, ^BOOL(BNView *v) { return shows(v); }); }

/* A column has no view of its own. An assistive tool may keep it, so it stays the same one. */
@interface BNColumn : NSAccessibilityElement {
@public
    __weak BNView *table;
    NSInteger number;
}
@end
@implementation BNColumn
- (NSArray<BNView *> *)cells {
    NSMutableArray *out = [NSMutableArray array];
    BNView *t = table;
    if (!t || !is_table(t)) return out;
    NSUInteger ahead = ahead_in_rows(t);
    for (BNView *row in rows_of(t)) {
        BNView *c = at_place(cells_of(row), number, ahead);
        if (c) [out addObject:c];
    }
    return out;
}
- (NSAccessibilityRole)accessibilityRole { return NSAccessibilityColumnRole; }
- (NSString *)accessibilityRoleDescription { return NSAccessibilityRoleDescription(NSAccessibilityColumnRole, nil); }
- (id)accessibilityParent { return table; }
- (id)accessibilityWindow { return table.window; }
- (id)accessibilityTopLevelUIElement { return table.window; }
- (BOOL)isAccessibilityElement { return YES; }
- (BOOL)isAccessibilityEnabled { return YES; }
- (NSInteger)accessibilityIndex { return number; }
- (NSArray *)accessibilityChildren { return self.cells; }
- (NSArray *)accessibilityRows { return self.cells; }
- (NSArray *)accessibilityVisibleRows { return shown_of(self.cells); }
- (id)accessibilityHeader { BNView *t = table; return t ? headers_of(t, number).firstObject : nil; }
- (NSRect)accessibilityFrame {
    NSRect all = NSZeroRect;
    for (BNView *c in self.cells) all = NSUnionRect(all, bn_on_screen(c, c.bounds));
    return all;
}
@end

static NSArray<BNColumn *> *column_elements(BNView *table) {
    NSUInteger n = columns_of(table);
    if (!table->columns) table->columns = [NSMutableArray array];
    while (table->columns.count > n) [table->columns removeLastObject];
    while (table->columns.count < n) {
        BNColumn *c = [BNColumn new];
        c->table = table;
        c->number = (NSInteger)table->columns.count;
        [table->columns addObject:c];
    }
    return table->columns;
}

/* -1 where a table has no say in it. */
int bn_table_allows(BNView *v, SEL s) {
    const SEL of_table[] = {@selector(accessibilityRows), @selector(accessibilityVisibleRows), @selector(accessibilitySelectedRows), @selector(accessibilityColumns), @selector(accessibilityVisibleColumns),
                            @selector(accessibilityRowCount), @selector(accessibilityColumnCount), @selector(accessibilityCellForColumn:row:), @selector(accessibilityHeader)};
    for (size_t i = 0; i < sizeof of_table / sizeof *of_table; i++) if (sel_isEqual(s, of_table[i])) return is_table(v);
    if (sel_isEqual(s, @selector(accessibilityVisibleCells))) return is_table(v) || is_row(v);
    if (sel_isEqual(s, @selector(accessibilityRowIndexRange)) || sel_isEqual(s, @selector(accessibilityColumnIndexRange))) return is_cell(v);
    if (sel_isEqual(s, @selector(accessibilityColumnHeaderUIElements))) return is_table(v) || is_cell(v);
    if (sel_isEqual(s, @selector(accessibilityIndex))) return is_row(v);
    return -1;
}

static const NSRange nowhere = {NSNotFound, 0};
static NSRange at_most_one(NSUInteger place) { return place == NSNotFound ? nowhere : NSMakeRange(place, 1); }

@implementation BNView (Table)
- (NSArray *)accessibilityRows { return is_table(self) ? rows_of(self) : nil; }
- (NSArray *)accessibilityVisibleRows { return is_table(self) ? shown_of(rows_of(self)) : nil; }
- (NSArray *)accessibilitySelectedRows {
    return is_table(self) ? those(rows_of(self), ^BOOL(BNView *v) { return v->access.selected == 2; }) : nil;
}
- (NSArray *)accessibilityColumns { return is_table(self) ? column_elements(self) : nil; }
- (NSArray *)accessibilityVisibleColumns {
    return is_table(self) ? those(column_elements(self), ^BOOL(BNColumn *c) { return c.accessibilityVisibleRows.count > 0; }) : nil;
}
- (NSInteger)accessibilityRowCount { return is_table(self) ? (NSInteger)count_of(rows_of(self), ahead_in(rows_of(self))) : 0; }
- (NSInteger)accessibilityColumnCount { return is_table(self) ? (NSInteger)columns_of(self) : 0; }
- (id)accessibilityCellForColumn:(NSInteger)column row:(NSInteger)row {
    BNView *r = is_table(self) ? at_place(rows_of(self), row, ahead_in(rows_of(self))) : nil;
    return r ? at_place(cells_of(r), column, ahead_in_rows(self)) : nil;
}
/* The first row with column headers in it. */
- (id)accessibilityHeader {
    BNView *h = is_table(self) ? headers_of(self, -1).firstObject : nil;
    return h ? around(h, is_row) : nil;
}
- (NSArray *)accessibilityVisibleCells {
    if (is_row(self)) return shown_of(cells_of(self));
    if (!is_table(self)) return nil;
    NSMutableArray *out = [NSMutableArray array];
    for (BNView *row in rows_of(self)) [out addObjectsFromArray:shown_of(cells_of(row))];
    return out;
}
- (NSArray *)accessibilityColumnHeaderUIElements {
    if (is_table(self)) return headers_of(self, -1);
    BNView *row = is_cell(self) ? around(self, is_row) : nil, *t = row ? around(row, is_table) : nil;
    NSUInteger at = t ? place_of(self, cells_of(row), ahead_in_rows(t)) : NSNotFound;
    return at == NSNotFound ? nil : headers_of(t, (NSInteger)at);
}
- (NSInteger)accessibilityIndex {
    BNView *t = is_row(self) ? around(self, is_table) : nil;
    return t ? (NSInteger)place_of(self, rows_of(t), ahead_in(rows_of(t))) : 0;
}
- (NSRange)accessibilityRowIndexRange {
    BNView *row = is_cell(self) ? around(self, is_row) : nil, *t = row ? around(row, is_table) : nil;
    return t ? at_most_one(place_of(row, rows_of(t), ahead_in(rows_of(t)))) : nowhere;
}
- (NSRange)accessibilityColumnIndexRange {
    BNView *row = is_cell(self) ? around(self, is_row) : nil, *t = row ? around(row, is_table) : nil;
    return t ? at_most_one(place_of(self, cells_of(row), ahead_in_rows(t))) : nowhere;
}
@end
