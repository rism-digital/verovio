/**
 * EditorAction and related types.
 */
export interface CommitAction {
    action: "commit";
}
export interface CopyAction {
    action: "copy";
    param: {
        elementId: string;
    };
}
export interface ChainAction {
    action: "chain";
    param: EditorAction[];
}
export interface ContextAction {
    action: "context";
    param: {
        elementId: string;
        document?: "scores";
    };
}
export interface DeleteAction {
    action: "delete";
    param: {
        elementId: string;
        backspace?: boolean;
    };
}
export interface DeleteContentAction {
    action: "deleteContent";
    param: {
        elementId: string;
        /** Supply a non-empty list of MEI names to delete matching descendants only. */
        elementNames?: string[];
    };
}
export interface CutAction {
    action: "cut";
    param: {
        elementId: string;
    };
}
export type EditActionDrag = {
    action: "drag";
    param:
        | { phase: "start"; startX: number; startY: number }
        | { phase: "move"; dx: number; dy: number }
        | { phase: "end"; dx: number; dy: number };
};
export interface GetScoreDefAction {
    action: "getScoreDef";
    param: Record<string, never>;
}
export interface GetScoreDefKeySigAction {
    action: "getScoreDefKeySig";
    param: {
        selected: boolean;
    };
}
export interface GetScoreDefMeterSigAction {
    action: "getScoreDefMeterSig";
    param: {
        selected: boolean;
    };
}
export interface GetScoreDefStaffDefAction {
    action: "getScoreDefStaffDef";
    param: {
        scoreDefId: string;
        staffN: number;
    };
}
export interface GetScoreDefStaffGrpAction {
    action: "getScoreDefStaffGrp";
    param: {
        selected: boolean;
    };
}
export interface InsertAction {
    action: "insert";
    param: {
        elementName: string;
        elementId: string;
        insertMode: "appendChildNoDuplicate" | "insertBefore" | "insertAfter"
    };
}
export interface InsertControlAction {
    action: "insertControl";
    param: {
        elementName: string;
        startId: string;
        endId: string;
    }
}
export interface InsertCursorByDurAction {
    action: "insertCursorByDur";
    param: {
        dur: string;
        dots?: number;
    }
}
export interface InsertCursorByPitchAction {
    action: "insertCursorByPitch";
    param: (
        | { pname: string, midi?: never }
        | { midi: number, pname?: never }
    ) & {
        oct?: number;
        accid?: string;
    }
}
export interface InsertCursorByTypeAction {
    action: "insertCursorByType";
    param: {
        type: "rest" | "tie" | "copy";
    }
}
export interface InsertCursorContainerAction {
    action: "insertCursorContainer";
    param: {
        container: "tuplet" | "graceGrp";
    }
}
export interface InsertMeasureAction {
    action: "insertMeasure";
    param: {
        elementId?: string;
        number: number;
        insertBefore?: boolean;
    }
}
export interface InsertScoreDefAction {
    action: "insertScoreDef";
    param: {
        elementId: string;
        insertBefore?: boolean;
    }
}
export interface InsertNoteAction {
    action: "insertNote";
    param: {
        elementId: string;
        pname: string;
        oct?: number;
        accid?: string;
        accidGes?: string;
        dots?: number;
    } & (
        | { dur: string; chordMode?: never; }
        | { chordMode: boolean; dur?: never; }
    )
}
export interface InsertRestAction {
    action: "insertRest";
    param: {
        elementId: string;
        dur: string;
        dots?: number;
    }
}
export interface KeyDownAction {
    action: "keyDown";
    param: {
        elementId: string;
        key: number;
        shiftKey?: boolean;
        ctrlKey?: boolean;
    };
}
export interface NavigateAction {
    action: "navigate";
    param: {
        elementId: string;
        direction: number;
    };
}
export interface PasteAction {
    action: "paste";
    param: {
        elementId: string;
    };
}
export interface PropertiesAction {
    action: "properties";
    param: {
        scoreDef?: string;
    };
}
export interface RedoAction {
    action: "redo";
}
export interface ResetCursorAction {
    action: "resetCursor";
    param: {
        maintainChordMode?: boolean;
    }
}
export interface ResetCursorContainerAction {
    action: "resetCursorContainer";
}
export interface SelectAction {
    action: "select";
    param:
        | { elementId: string; secondary?: boolean; custom?: "parentChord" | "parentMeasure" | "firstDescendantText" }
        | { elementId?: string; secondary?: false; custom: "layer" };
}
export interface SetAction {
    action: "set";
    param: {
        elementId: string;
        attribute: string;
        value: string;
    };
}
export interface SetScoreDefAction {
    action: "setScoreDef";
    param: {
        subTree: EditorResponseScoreDef;
    };
}
export interface SetScoreDefKeySigAction {
    action: "setScoreDefKeySig";
    param: {
        selected: boolean;
        subTree: EditorResponseScoreDef;
    };
}
export interface SetScoreDefMeterSigAction {
    action: "setScoreDefMeterSig";
    param: {
        selected: boolean;
        subTree: EditorResponseScoreDef;
    };
}
export interface SetScoreDefStaffDefAction {
    action: "setScoreDefStaffDef";
    param: {
        scoreDefId: string;
        staffN: number;
        subTree: EditorResponseScoreDef;
    };
}
export interface SetScoreDefStaffGrpAction {
    action: "setScoreDefStaffGrp";
    param: {
        selected: boolean;
        subTree: EditorResponseScoreDef;
    };
}
type CursorInputMode = "pitchFirst" | "durationFirst" | "combined" | "mouse";

export interface SetCursorAction {
    action: "setCursor";
    param: {
        elementId?: string;
        inputMode: CursorInputMode;
        chordMode: boolean;
        autoBeam: boolean;
    }
}
export interface UndoAction {
    action: "undo";
}
export interface UpdateCursorAction {
    action: "updateCursor";
    param: (
        | { chordMode: boolean; restMode?: never; tieMode?: never }
        | { restMode: boolean; chordMode?: never; tieMode?: never }
        | { tieMode: "tie" | "copy"; chordMode?: never; restMode?: never }
    );
}
export interface UpdatePitchAction {
    action: "updatePitch";
    param: {
        elementId: string;
        pname?: string;
        oct?: number;
        accid?: string;
        midi?: number;
    }
}
export interface UpdateScoreDefAction {
    action: "updateScoreDef";
    param: {
        update:
            | "insertAbove"
            | "insertBelow"
            | "insertLayer"
            | "moveUp"
            | "moveDown"
            | "deleteStaff"
            | "deleteLayer";
    };
}
export type EditorAction =
    | CommitAction
    | CopyAction
    | ChainAction
    | ContextAction
    | CutAction
    | DeleteAction
    | DeleteContentAction
    | EditActionDrag
    | GetScoreDefAction
    | GetScoreDefKeySigAction
    | GetScoreDefMeterSigAction
    | GetScoreDefStaffDefAction
    | GetScoreDefStaffGrpAction
    | InsertAction
    | InsertControlAction
    | InsertCursorByDurAction
    | InsertCursorByPitchAction
    | InsertCursorByTypeAction
    | InsertCursorContainerAction
    | InsertMeasureAction
    | InsertScoreDefAction
    | InsertNoteAction
    | InsertRestAction
    | KeyDownAction
    | NavigateAction
    | PasteAction
    | PropertiesAction
    | RedoAction
    | ResetCursorAction
    | ResetCursorContainerAction
    | SelectAction
    | SetAction
    | SetScoreDefAction
    | SetScoreDefKeySigAction
    | SetScoreDefMeterSigAction
    | SetScoreDefStaffDefAction
    | SetScoreDefStaffGrpAction
    | SetCursorAction
    | UndoAction
    | UpdateCursorAction
    | UpdatePitchAction
    | UpdateScoreDefAction;

/**
 * EditorStatus and related types.
 */
type EditorStatusStatus = "OK" | "FAILURE";
type EditorStatusMessage = {
    status: EditorStatusStatus;
    message: string;
    elementId?: string;
    newStaffId?: string;
    uuid?: string[];
}
type EditorStatusInsertion = {
    oct: number;
    pname: string;
    dur: string;
    dots: number;
    inputMode: CursorInputMode;
    chordMode: boolean;
    restMode: boolean;
    autoBeam: boolean;
    accid: string;
    accidImplicit: boolean;
}
type EditorStatusLayerSelection = {
    id: string;
    element: string;
    secondaryId?: undefined;
    staffN: number;
    layerN: number;
    set: string[];
}
type EditorStatusInfo = {
    chainedId: string;
    canUndo: boolean;
    canRedo: boolean;
    canCopyOrCut: boolean;
    canPaste: boolean;
    isMensuralMusicOnly: boolean;
    invalidLayout?: boolean;
} & (
    | { selectMode: "layer"; selection: EditorStatusLayerSelection }
    | { selectMode?: undefined; selection?: { id: string; element: string; secondaryId?: string } }
) & (
    | { insertMode: true; insertion: EditorStatusInsertion; }
    | { insertMode: false; insertion?: undefined; }
)
export type EditorStatus =
  | { status: EditorStatusStatus; } & (EditorStatusInfo | EditorStatusMessage) // If status exists, expect extra fields
  | { status?: undefined; } & EditorStatusInfo; // If status is undefined, only expect info

/**
 * EditorResponse and related types.
 */
type TreeNodeData = {
    id: string;
    element: string;
    text?: string;
    attributes?: Record<string, unknown>;
} & (
    | { isLeaf: false; children: TreeNodeData[] }
    | { isLeaf: true; children?: undefined }
)
type ReferenceTreeNodeData = TreeNodeData & { referenceAttribute: string };
type EditorResponseContent = {
    ancestors: TreeNodeData[];
    children: TreeNodeData[];
    context: TreeNodeData;
    object: TreeNodeData;
    referringElements: ReferenceTreeNodeData[];
    referencedElements: ReferenceTreeNodeData[];
}
// TODO @see MEIOutputExtended::ToJson()
type EditorResponseScoreDef = object;
export type EditorResponse = TreeNodeData | EditorResponseContent | EditorResponseScoreDef;
