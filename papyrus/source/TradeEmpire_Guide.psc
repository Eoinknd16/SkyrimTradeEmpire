Scriptname TradeEmpire_Guide extends Quest

Bool Property Rival Auto
Bool Property Network Auto
Int current = 0
ObjectReference destination

Event OnInit()
    If Network
        RegisterForModEvent("TradeEmpireNetwork", "OnGuide")
    ElseIf Rival
        RegisterForModEvent("TradeEmpireRivals", "OnGuide")
    Else
        RegisterForModEvent("TradeEmpireGuide", "OnGuide")
    EndIf
EndEvent

Function OnGuide(String eventName, String strArg, Float numArg, Form sender)
    Int objective = numArg as Int
    ObjectReference nextTarget = sender as ObjectReference
    If objective == current && nextTarget == destination
        Return
    EndIf
    ReferenceAlias pin = GetAlias(0) as ReferenceAlias
    If !pin
        Return
    EndIf
    If current > 0
        If objective > current && !Rival
            SetObjectiveCompleted(current)
        Else
            SetObjectiveDisplayed(current, false)
        EndIf
    EndIf
    pin.Clear()
    destination = nextTarget
    If Rival && objective == 0
        SetActive(false)
        current = 0
        Return
    EndIf
    If objective == 100
        current = 100
        If Network
            UnregisterForModEvent("TradeEmpireNetwork")
        Else
            UnregisterForModEvent("TradeEmpireGuide")
        EndIf
        CompleteQuest()
        Stop()
        Return
    EndIf
    If destination
        pin.ForceRefTo(destination)
    EndIf
    If current == 0
        SetActive(true)
    EndIf
    current = objective
    SetObjectiveCompleted(current, false)
    SetObjectiveDisplayed(current, true, true)
EndFunction
