--------------------------------------------------------------------------------
-- buck_bd_wrap.vhd - Projet GEI1093
-- Enveloppe de buck_top pour le block design : convertit seulement les types.
--
-- Raison : un module VHDL place dans un block design Vivado ne peut avoir que
-- des ports std_logic / std_logic_vector. buck_top utilise t_etat (signed de
-- 48 bits) et unsigned(7 downto 0). Ici, aucun bit n'est modifie : on change
-- seulement la facon dont VHDL lit ces bits. Le calcul valide est intact.
--------------------------------------------------------------------------------
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;

entity buck_bd_wrap is
    port (
        clk        : in  std_logic;                      -- 100 MHz
        resetn     : in  std_logic;                      -- reset actif bas
        rapport_in : in  std_logic_vector(7 downto 0);   -- 0..250
        e          : in  std_logic_vector(47 downto 0);  -- f.c.e.m.
        x_il_neg   : out std_logic_vector(47 downto 0);  -- -iL
        x_vc       : out std_logic_vector(47 downto 0);  -- vC
        x_ia       : out std_logic_vector(47 downto 0);  -- ia
        sw_diode   : out std_logic;
        gw         : out std_logic;
        rapport    : out std_logic_vector(7 downto 0);
        pret       : out std_logic;
        top_200ns  : out std_logic;
        top_10us   : out std_logic;
        top_mli    : out std_logic
    );
end buck_bd_wrap;

architecture rtl of buck_bd_wrap is
    signal s_x1, s_x2, s_x3 : signed(47 downto 0);
    signal s_rapport        : unsigned(7 downto 0);
begin
    u_buck : entity work.buck_top
        port map (
            clk        => clk,
            resetn     => resetn,
            rapport_in => unsigned(rapport_in),   -- conversion d'entree
            e          => signed(e),              -- conversion d'entree
            x_il_neg   => s_x1,
            x_vc       => s_x2,
            x_ia       => s_x3,
            sw_diode   => sw_diode,
            gw         => gw,
            rapport    => s_rapport,
            pret       => pret,
            top_200ns  => top_200ns,
            top_10us   => top_10us,
            top_mli    => top_mli
        );

    -- conversions de sortie
    x_il_neg <= std_logic_vector(s_x1);
    x_vc     <= std_logic_vector(s_x2);
    x_ia     <= std_logic_vector(s_x3);
    rapport  <= std_logic_vector(s_rapport);
end rtl;
