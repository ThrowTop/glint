-- Find and paste special characters: "sym arrow".
--
-- "sym arrow" finds special characters by name: arrows, mathematics, Greek, money, punctuation. Enter pastes one, Shift+Enter
-- too and stays open for the next.

local all = {}
for character, name in ([[
→ right arrow|← left arrow|↑ up arrow|↓ down arrow|↔ left right arrow|↕ up down arrow|⇒ double right arrow implies|⇐ double left arrow|⇔ double arrow equivalent|↵ return enter arrow|↩ back arrow|↪ forward arrow|↗ up right arrow|↘ down right arrow|➜ heavy right arrow
× times multiply|÷ divide|± plus minus|≠ not equal|≈ almost equal about|≤ less or equal|≥ greater or equal|∞ infinity|√ square root|∛ cube root|∑ sum sigma|∏ product|∫ integral|∂ partial derivative|∆ delta difference|∇ nabla gradient|∈ element of|∉ not element of|∅ empty set|∩ intersection|∪ union|⊂ subset|⊆ subset or equal|∀ for all|∃ exists|¬ not|∧ and|∨ or|⊕ xor|· middle dot|° degree|′ prime minute feet|″ double prime second inch|‰ per mille|¼ quarter|½ half|¾ three quarters|⅓ third|⅔ two thirds|¹ superscript one|² squared superscript two|³ cubed superscript three|⁴ superscript four|ⁿ superscript n|₀ subscript zero|₁ subscript one|₂ subscript two
α alpha greek|β beta greek|γ gamma greek|δ delta greek|ε epsilon greek|ζ zeta greek|η eta greek|θ theta greek|λ lambda greek|μ mu micro greek|ν nu greek|ξ xi greek|π pi greek|ρ rho greek|σ sigma greek|τ tau greek|φ phi greek|χ chi greek|ψ psi greek|ω omega greek|Γ capital gamma greek|Δ capital delta greek|Θ capital theta greek|Λ capital lambda greek|Σ capital sigma greek|Φ capital phi greek|Ψ capital psi greek|Ω capital omega ohm greek
€ euro money|£ pound money|¥ yen yuan money|¢ cent money|₿ bitcoin money|₹ rupee money|₽ ruble money|₩ won money|₺ lira money
— em dash|– en dash|… ellipsis dots|• bullet|‣ triangle bullet|« left guillemet quote|» right guillemet quote|“ left double quote|” right double quote|‘ left single quote|’ right single quote apostrophe|„ low double quote|¿ inverted question mark|¡ inverted exclamation mark|§ section paragraph|¶ pilcrow paragraph|† dagger|‡ double dagger|© copyright|® registered|™ trademark|№ number numero|ª feminine ordinal|º masculine ordinal
✓ check mark|✗ cross mark|★ star filled|☆ star|● circle filled|○ circle|■ square filled|□ square|▲ triangle up|▼ triangle down|▶ triangle right play|◀ triangle left|◆ diamond filled|◇ diamond|♠ spade|♥ heart|♦ diamond card|♣ club|♪ note music|♫ notes music|☀ sun|☁ cloud|☎ telephone|⌘ command mac key|⌥ option mac key|⇧ shift mac key|⌃ control mac key|⎋ escape mac key|⌫ delete backspace key
é e acute|è e grave|ê e circumflex|ë e diaeresis|á a acute|à a grave|â a circumflex|ä a umlaut|å a ring|æ ae|ç c cedilla|í i acute|ï i diaeresis|ñ n tilde|ó o acute|ö o umlaut|ø o stroke|œ oe|ß sharp s eszett|ú u acute|ü u umlaut|ij ij dutch
]]):gmatch("([^%s|]+) ([^|\n]+)") do
    all[#all + 1] = { character, name }
end

glint.command("sym", { title = "Special Characters", subtitle = "Arrows, mathematics, Greek and more", symbol = "textformat", words = "unicode symbol character accent" },
    function(query)
        local words, rows = {}, { columns = 10 }
        for word in query:lower():gmatch("%S+") do words[#words + 1] = word end
        for _, each in ipairs(all) do
            local fits = true
            for _, word in ipairs(words) do fits = fits and each[2]:find(word, 1, true) ~= nil end
            if fits then
                rows[#rows + 1] = { title = each[2]:sub(1, 1):upper() .. each[2]:sub(2), symbol = each[1], actionTitle = "Paste", again = true,
                    action = function() glint.paste(each[1]) end, actions = {
                        { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = function() glint.copy(each[1]) end } } }
            end
        end
        if #rows == 0 then return { { title = "Nothing was found", symbol = "textformat" } } end
        return rows
    end)
