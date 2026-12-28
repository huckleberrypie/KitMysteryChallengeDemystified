-- Fixes for bugs in the game's own scripts. The files of the game stay as they are.
--
--   after("Scripts/Name.lua", function() ... end)
--
-- runs the function each time that the script has been loaded. It sees everything the script has defined: it can
-- add to a table, change a value or replace a function. The file is read when the program starts. Only here, and only
-- while it is read, there is also setfenv.
-- To play with a bug of the original, put "--" in front of its lines.
-- Two parts are no fixes: the notes for the achievements, and the last one, which helps the mysteries of packages, whose number is a text.

-- The $7.00 card of the piggy bank (lumber for a bigger bedroom). Its flag is the only one of the nine that is missing
-- from the lists of what belongs to a notebook. The purchase was forgotten after loading, and Kit had to pay again.
after("Scripts/SaveString.lua", function()
    table.insert(FlagNames, "Flag_Bought700")                                      -- set to false for a new notebook
    LuaVar.SaveGameVariables = LuaVar.SaveGameVariables .. ";Flag_Bought700"       -- written to the save slot
end)

-- Not a fix: two notes for the achievements, see achievements.xml. They belong to a notebook, so they are saved with it: how many failed accusations have been
-- looked at, and the mysteries in which one of them was of the wrong person.
after("Scripts/SaveString.lua", function()
    table.insert(NumberNames, "Number_FaultsSeen")
    LuaVar.SaveGameVariables = LuaVar.SaveGameVariables .. ";Number_FaultsSeen"
    for mystery = 1, 5 do
        table.insert(FlagNames, "Flag_Mys" .. mystery .. "Accused")
        LuaVar.SaveGameVariables = LuaVar.SaveGameVariables .. ";Flag_Mys" .. mystery .. "Accused"
    end
end)

-- Mystery 2, dining room: tapping Aunt Millie. She has to take an empty feed sack as long as Kit does not have the dress
-- that is made of it. For the orange sack, the script asks the opposite. So she did not take it here, and once Kit had the
-- dress, she did not say a word. Kit could not ask her about the necklace, and the mystery did not go on.
local setfenv = setfenv
after("Scripts/Scripts_DiningRoom_Mys2.lua", function()
    local tap = Area.AuntMillie_OnTap
    if not tap then return end
    -- The script itself stays. What it reads about the sacks is put right: one is there if one is waiting to be sewn.
    local function sack_waiting()
        return LuaVar.Flag_GreenFeedSackObtained and not LuaVar.Flag_GotGreenDress or LuaVar.Flag_OrangeFeedSackObtained and not LuaVar.Flag_GotOrangeDress
    end
    local seen = setmetatable({}, {
        __index = function(_, name)
            if name == "Flag_GreenFeedSackObtained" then return sack_waiting() end
            if name == "Flag_GotGreenDress" or name == "Flag_OrangeFeedSackObtained" then return false end
            return LuaVar[name]
        end,
        __newindex = function(_, name, value) LuaVar[name] = value end,
    })
    setfenv(tap, setmetatable({ LuaVar = seen }, { __index = _G, __newindex = _G }))
end)

-- Mystery 5, sleeping porch: tapping Charlie before the stranger has been chased out of the yard. The script looked for
-- the evidence "someone is sneaking around" outside of LuaVar and stopped with an error, so nobody ever heard his warning.
after("Scripts/Scripts_SleepingPorch_Mys5.lua", function()
    local tap = Area.Charlie_OnTap
    function Area.Charlie_OnTap()
        -- Once Charlie has given his warning, he only chats. The script would go on to the talk about how he chased the
        -- stranger away, which has not happened yet, and open the next part of the story.
        local warned = LuaVar.Item_TestSomeoneSneaking > 0 and not LuaVar.Flag_Mys5ChasedHoboAway
        local expected_downtown = LuaVar.Flag_Mys5ArrivedAtGeneralStore and not LuaVar.Flag_Mys5WentIntoStore
        if warned and not expected_downtown and ConfrontationIsStarting() ~= 1 then
            FaceActor3D("Player", "Charlie")
            FaceActor3D("Charlie", "Player")
            DefaultDialog("Charlie")
        else
            Item_TestSomeoneSneaking = LuaVar.Item_TestSomeoneSneaking     -- this is where the script looks
            tap()
        end
    end
end)

-- Eight places have a coin that lies hidden until Kit finds it. In the original, the script of each mystery puts it away. A mystery of a
-- package gets that for nothing, or the coin would lie there in the open.
local coins = {
    Attic = "AtticChair", DiningRoom = "DiningRoomTable", FrontYard = "FrontyardPalm", GeneralStore = "GeneralStoreBarrel",
    Livingroom = "LivingRoomCouch", RuthieStreet = "RuthieStreetHedgeCorner", School_Class = "ClassroomRadiator", School_Outside = "SchoolFountain",
}
for place, coin in pairs(coins) do
    after("Scripts/Scripts_" .. place .. ".lua", function()
        local lies_there = LuaVar["Flag_FoundCoin" .. coin] and not LuaVar["Flag_GotCoin" .. coin]
        if type(LuaVar.Number_Mystery) == "string" and not lies_there then NodeRemove3D("^Item_Coin") end
    end)
end
