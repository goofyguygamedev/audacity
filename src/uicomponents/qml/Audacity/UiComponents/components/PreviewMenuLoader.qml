/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * daw/main: a copy of muse's StyledMenuLoader.qml with a play button hugging the right side of
 * items that have `preview: true` (the MIDI pattern picker). Clicking it sends previewMenuItem(id)
 * and keeps the menu open; the item whose id is `previewingId` shows a stop button instead.
 * Copied rather than changed in place because muse is a submodule we don't edit.
 */
pragma ComponentBehavior: Bound

import QtQuick

import Muse.UiComponents

Loader {
    id: loader

    signal handleMenuItem(string itemId)
    signal previewMenuItem(string itemId)
    signal favouriteMenuItem(string itemId)
    signal openPrevMenu()
    signal openNextMenu()
    signal opened()
    signal closed(bool force)

    property PreviewMenu menu: loader.item as PreviewMenu
    property string previewingId: ""
    //! daw/main: id -> submenu items, for items with `lazySubmenu` (see PreviewMenu)
    property var subMenuProvider: null
    property Item menuAnchorItem: null
    property bool hasSiblingMenus: false
    property var placementPolicies: PopupView.Default
    property var parentWindow: null
    property bool isSearchable: false
    property alias isMenuOpened: loader.active

    property string accessibleName: ""

    QtObject {
        id: prv


        function loadMenu() {
            loader.active = true
        }

        function unloadMenu(force) {
            loader.active = false
            Qt.callLater(loader.closed, force)
        }
    }

    active: false

    sourceComponent: PreviewMenu {
        id: itemMenu

        previewingId: loader.previewingId
        subMenuProvider: loader.subMenuProvider

        onPreviewMenuItem: function(itemId) {
            loader.previewMenuItem(itemId)
        }
        onFavouriteMenuItem: function(itemId) {
            loader.favouriteMenuItem(itemId)
        }

        openPolicies: PopupView.NoActivateFocus
        focusPolicies: PopupView.NoFocus

        accessibleName: loader.accessibleName
        hasSiblingMenus: loader.hasSiblingMenus
        placementPolicies: loader.placementPolicies
        parentWindow: loader.parentWindow
        isSearchable: loader.isSearchable

        onHandleMenuItem: function(itemId) {
            itemMenu.close()
            Qt.callLater(loader.handleMenuItem, itemId)
        }

        onOpenPrevMenu: {
           Qt.callLater(loader.openPrevMenu)
        }

        onOpenNextMenu: {
            Qt.callLater(loader.openNextMenu)
        }

        onClosed: function(force) {
            Qt.callLater(prv.unloadMenu, force)
        }

        onOpened: {
            focusOnOpenedMenuTimer.start()
        }
    }

    function open(model, x = -1, y = -1) {
        prv.loadMenu()

        var menu = loader.menu
        menu.parent = loader.parent
        menu.anchorItem = menuAnchorItem

        update(model, x, y)
        menu.open()

        Qt.callLater(loader.opened)
    }

    function toggleOpened(model, x = -1, y = -1) {
        prv.loadMenu()

        var menu = loader.menu
        if (menu.isOpened) {
            menu.close()
            return
        }

        open(model, x, y)
    }

    function toggleOpenedWithAlign(model, align) {
        prv.loadMenu()

        loader.menu.preferredAlign = align

        toggleOpened(model)
    }

    function close() {
        if (loader.isMenuOpened) {
            loader.menu.close()
        }
    }

    function update(model, x = -1, y = -1) {
        var menu = loader.menu
        if (!Boolean(menu)) {
            return
        }

        menu.closeSubMenu()

        menu.model = model

        if (x !== -1) {
            menu.x = x
        } else {
            menu.x = 0
        }

        if (y !== -1) {
            menu.y = y
        } else {
            menu.y = Qt.binding(() => menu.parent?.height ?? 0)
        }
    }

    Timer {
        id: focusOnOpenedMenuTimer

        interval: 50
        running: false
        repeat: false

        onTriggered: {
            if (loader.menu) {
                loader.menu.requestFocus()
            }
        }
    }
}
