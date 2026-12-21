import QtQuick

// A collection's menu (see RowMenu), as in the system library: Rename and Delete. The
// favourites (see Favourites) can't be renamed, as they're found by name.
RowMenu {
    id: collectionMenu
    // The collection's row
    property var collection: ({})

    signal renameChosen(var collection)
    signal deleteChosen(var collection)

    onOpening: collection = shownRow.group

    PopupMenuItem {
        visible: collectionMenu.collection.id !== bookOrbit.favourites.collectionId
        icon: "e3_menu_rename"
        text: qsTr("Rename", "@Rename")
        onClicked: {
            collectionMenu.close()
            collectionMenu.renameChosen(collectionMenu.collection)
        }
    }
    PopupMenuItem {
        icon: "trash"
        text: qsTr("Delete", "@Delete")
        onClicked: {
            collectionMenu.close()
            collectionMenu.deleteChosen(collectionMenu.collection)
        }
    }
}
