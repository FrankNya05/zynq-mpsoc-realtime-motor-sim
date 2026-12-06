--------------------------------------------------------------------------------
-- gen_mli.vhd
-- Projet GEI1093 - Generateur MLI 20 kHz (commande de l'interrupteur S)
--
-- Principe : la periode MLI contient 250 pas de 200 ns, numerotes de 0 a 249
-- par cpt_mli (fourni par base_temps). L'interrupteur est ferme (gw = '1')
-- pendant les "rapport" premiers pas de la periode :
--
--      gw = '1'  si  cpt_mli < rapport      (rapport de 0 a 250)
--
--   rapport = 0   -> S toujours ouvert    (0 %)
--   rapport = 125 -> S ferme la moitie du temps (50 %)
--   rapport = 250 -> S toujours ferme     (100 %)
--
-- Le rapport cyclique demande (rapport_in) n'est pris en compte qu'au debut
-- de chaque periode MLI (top_mli). Un changement en cours de periode
-- n'a d'effet qu'a la periode suivante.
-- Une valeur superieure a 250 est limitee a 250.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity gen_mli is
    generic (
        N_PAS_PAR_MLI : positive := 250
    );
    port (
        clk        : in  std_logic;
        resetn     : in  std_logic;
        top_mli    : in  std_logic;                -- debut de periode (base_temps)
        cpt_mli    : in  unsigned(7 downto 0);     -- pas courant 0..249 (base_temps)
        rapport_in : in  unsigned(7 downto 0);     -- rapport cyclique demande, 0..250
        rapport    : out unsigned(7 downto 0);     -- rapport cyclique applique
        gw         : out std_logic                 -- commande de S : '1' = ferme
    );
end gen_mli;

architecture rtl of gen_mli is

    constant RAPPORT_MAX : unsigned(7 downto 0) := to_unsigned(N_PAS_PAR_MLI, 8);

    signal rapport_lim : unsigned(7 downto 0);                    -- demande limitee a 250
    signal rapport_reg : unsigned(7 downto 0) := (others => '0'); -- valeur memorisee
    signal rapport_eff : unsigned(7 downto 0);                    -- valeur utilisee

begin

    -- 1) Limitation de la demande a 250
    rapport_lim <= RAPPORT_MAX when rapport_in > RAPPORT_MAX else rapport_in;

    -- 2) Memorisation au debut de chaque periode MLI
    process(clk)
    begin
        if rising_edge(clk) then
            if resetn = '0' then
                rapport_reg <= (others => '0');
            elsif top_mli = '1' then
                rapport_reg <= rapport_lim;
            end if;
        end if;
    end process;

    -- 3) Valeur utilisee : pendant le coup d'horloge ou top_mli vaut '1',
    --    le registre n'est pas encore a jour ; on prend donc directement la
    --    nouvelle demande pour que le pas 0 de la periode soit deja correct.
    rapport_eff <= rapport_lim when top_mli = '1' else rapport_reg;

    -- 4) Comparaison
    gw      <= '1' when cpt_mli < rapport_eff else '0';
    rapport <= rapport_eff;

end rtl;
